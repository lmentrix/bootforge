// SPDX-License-Identifier: MIT
//
//   ____              _   _____
//  | __ )  ___   ___ | |_|  ___|__  _ __ __ _  ___
//  |  _ \ / _ \ / _ \| __| |_ / _ \| '__/ _` |/ _ \
//  | |_) | (_) | (_) | |_|  _| (_) | | | (_| |  __/
//  |____/ \___/ \___/ \__|_|  \___/|_|  \__, |\___|
//                                       |___/
//
// Command-line front end.
#include "cli.hpp"

#include <CLI/CLI.hpp>

#include <cstdlib>

using namespace bf;
using namespace bf::cli;

namespace {

void add_target_flags(CLI::App* cmd, TargetPolicy& p) {
    cmd->add_flag("-y,--yes", p.assume_yes, "Do not ask for confirmation");
    cmd->add_flag("--force", p.force, "Allow non-removable drives and unidentified devices");
    cmd->add_flag("--unmount", p.unmount, "Unmount filesystems on the drive first");
}

} // namespace

int main(int argc, char** argv) {
    CLI::App app{"BootForge — create bootable USB drives, format and test flash media.\n"};
    app.name("bootforge");
    app.set_version_flag("-V,--version", std::string("bootforge ") + bf::version);
    app.require_subcommand(1);
    app.fallthrough();
    app.footer("\nRun `bootforge <command> --help` for details. Documentation: https://lmentrix.github.io/bootforge/");

    GlobalOptions g;
    bool no_color = false;
    app.add_flag("--json", g.json, "Machine-readable JSON output");
    app.add_flag("-q,--quiet", g.quiet, "Only print errors and results");
    app.add_flag("--no-color", no_color, "Disable coloured output (also honours NO_COLOR)");

    // list
    ListOptions lo;
    auto* list = app.add_subcommand("list", "List removable drives");
    list->alias("ls");
    list->add_flag("-a,--all", lo.all, "Include fixed and virtual drives");

    // info
    InfoOptions io;
    auto* info_cmd = app.add_subcommand("info", "Inspect an image (or drive): type, boot support, partitions");
    info_cmd->alias("inspect");
    info_cmd->add_option("path", io.path, "Image file or device")->required();

    // write
    WriteCmdOptions wo;
    auto* write = app.add_subcommand("write", "Write an image to a drive (raw / dd mode) and verify it");
    write->alias("flash");
    write->add_option("image", wo.image, "Image file (.iso, .img, .raw; optionally .gz/.xz/.zst)")
        ->required()->check(CLI::ExistingFile);
    write->add_option("device", wo.device, "Target drive, e.g. /dev/sdb, /dev/disk4, \\\\.\\PhysicalDrive2")->required();
    write->add_flag("--no-verify", wo.no_verify, "Skip the read-back verification pass");
    write->add_option("-b,--block-size", wo.block_size, "I/O block size")->capture_default_str();
    write->add_option("--hash", wo.hash, "Digest to compute while writing (sha256, sha1, md5, crc32, none)")
        ->capture_default_str();
    write->add_option("--expect", wo.expect, "Verify the image against this published checksum before writing");
    add_target_flags(write, wo.policy);

    // format
    FormatOptions fo;
    auto* format = app.add_subcommand("format", "Partition and format a drive (FAT32)");
    format->add_option("device", fo.device, "Target drive or image file")->required();
    format->add_option("-s,--scheme", fo.scheme, "Partition scheme: mbr, gpt or none (superfloppy)")
        ->capture_default_str()->check(CLI::IsMember({"mbr", "gpt", "none"}, CLI::ignore_case));
    format->add_option("-f,--fs", fo.fs, "Filesystem")->capture_default_str();
    format->add_option("-l,--label", fo.label, "Volume label (max 11 characters)")->capture_default_str();
    format->add_option("-c,--cluster-size", fo.cluster_size, "Cluster size, e.g. 4K, 32K (default: automatic)");
    format->add_option("--size", fo.size, "Create/extend an image file of this size, e.g. 256M");
    format->add_flag("--esp", fo.esp, "Mark the partition as an EFI System Partition");
    add_target_flags(format, fo.policy);

    // hash
    HashOptions ho;
    auto* hash = app.add_subcommand("hash", "Compute checksums of files or drives");
    hash->alias("sum");
    hash->add_option("files", ho.files, "Files to hash")->required();
    hash->add_option("-a,--algorithm", ho.algorithm, "sha256, sha1, md5, crc32 or all")->capture_default_str();
    hash->add_option("--expect", ho.expect, "Compare against this checksum (exit code 3 on mismatch)");

    // check
    CheckOptions co;
    auto* check = app.add_subcommand("check", "DESTRUCTIVE: scan for bad blocks and fake capacity");
    check->alias("badblocks");
    check->add_option("device", co.device, "Target drive")->required();
    check->add_option("-p,--passes", co.passes, "Number of patterns to test (1-4)")
        ->capture_default_str()->check(CLI::Range(1, 4));
    check->add_flag("--quick", co.quick, "Sample ~512 blocks across the drive (fast fake-drive check)");
    check->add_option("-b,--block-size", co.block_size, "Test block size")->capture_default_str();
    check->add_option("--limit", co.limit, "Only test the first N bytes");
    add_target_flags(check, co.policy);

    // wipe
    WipeOptions wi;
    auto* wipe = app.add_subcommand("wipe", "Erase partition tables and signatures (or the whole drive)");
    wipe->add_option("device", wi.device, "Target drive")->required();
    wipe->add_flag("--full", wi.full, "Zero the entire drive (slow)");
    add_target_flags(wipe, wi.policy);

    CLI11_PARSE(app, argc, argv);

    Terminal::init(no_color);
    install_signal_handlers();
    // JSON consumers cannot answer prompts.
    if (g.json) g.quiet = true;
    Terminal::set_quiet(g.quiet);

    try {
        if (*list) return cmd_list(g, lo);
        if (*info_cmd) return cmd_info(g, io);
        if (*write) return cmd_write(g, wo);
        if (*format) return cmd_format(g, fo);
        if (*hash) return cmd_hash(g, ho);
        if (*check) return cmd_check(g, co);
        if (*wipe) return cmd_wipe(g, wi);
    } catch (const Cancelled&) {
        fmt::print(stderr, "\n");
        error("Cancelled. The drive is in an incomplete state — rewrite or format it before use.");
        return 130;
    } catch (const VerifyError& e) {
        fmt::print(stderr, "\n");
        error(e.what());
        return 3;
    } catch (const std::exception& e) {
        fmt::print(stderr, "\n");
        error(e.what());
        return 1;
    }
    return 0;
}
