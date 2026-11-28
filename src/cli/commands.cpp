// SPDX-License-Identifier: MIT
#include "cli.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <iostream>

namespace bf::cli {
namespace {

using json = nlohmann::json;

std::string check_mark(bool v) {
    if (Terminal::unicode()) return v ? green("✔ yes") : dim("✘ no");
    return v ? green("yes") : dim("no");
}

std::uint64_t require_size(const std::string& text, const char* what) {
    auto v = parse_size(text);
    if (!v || *v == 0) throw Error(std::string("invalid ") + what + " '" + text + "'");
    return *v;
}

std::string lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

/// Guesses the algorithm of a published checksum by its length.
std::string algorithm_for_digest(const std::string& hex) {
    switch (hex.size()) {
    case 64: return "sha256";
    case 40: return "sha1";
    case 32: return "md5";
    case 8: return "crc32";
    default: throw Error("cannot tell the algorithm of checksum '" + hex + "' (expected 8, 32, 40 or 64 hex digits)");
    }
}

std::string hash_file(const std::string& path, const std::string& algorithm, bool quiet) {
    auto dev = BlockDevice::open(path);
    auto h = make_hasher(algorithm);
    AlignedBuffer buf(4 * MiB);
    ProgressBar bar(quiet);
    std::uint64_t pos = 0, size = dev->size();
    while (pos < size) {
        if (cancel_flag()) throw Cancelled();
        std::size_t n = static_cast<std::size_t>(std::min<std::uint64_t>(buf.size(), size - pos));
        dev->read_at(pos, buf.data(), n);
        h->update(buf.data(), n);
        pos += n;
        bar.update({algorithm, pos, size, double(pos) / double(size)});
    }
    bar.finish();
    return h->finish_hex();
}

json partitions_json(const PartitionTable& t) {
    json parts = json::array();
    for (const auto& p : t.partitions) {
        json j{{"first_lba", p.first_lba}, {"sectors", p.sector_count},
               {"size", p.sector_count * t.sector_size}, {"type", p.type_description()}};
        if (t.scheme == PartitionScheme::Mbr) {
            j["mbr_type"] = p.mbr_type;
            j["bootable"] = p.bootable;
        } else {
            j["type_guid"] = format_guid(p.type_guid);
            j["guid"] = format_guid(p.unique_guid);
            j["name"] = p.name;
        }
        parts.push_back(j);
    }
    return {{"scheme", to_string(t.scheme)}, {"sector_size", t.sector_size}, {"partitions", parts}};
}

void print_partitions(const PartitionTable& t) {
    fmt::print("\n  {} {}\n", bold("Partitions"), dim(std::string("(") + to_string(t.scheme) + ")"));
    fmt::print("  {}\n", dim(fmt::format("{:>3}  {:>12}  {:>10}  {:<22} {}", "#", "START", "SIZE", "TYPE", "")));
    int i = 1;
    for (const auto& p : t.partitions) {
        std::string extra = t.scheme == PartitionScheme::Gpt ? p.name : (p.bootable ? "active" : "");
        fmt::print("  {:>3}  {:>12}  {:>10}  {:<22} {}\n", i++, p.first_lba,
                   format_size(p.sector_count * t.sector_size), p.type_description(), dim(extra));
    }
}

void blank() {
    if (!Terminal::quiet()) fmt::print("\n");
}

template <typename F>
auto with_progress(bool quiet, F&& f) {
    ProgressBar bar(quiet);
    auto cb = [&](const Progress& p) { bar.update(p); };
    auto r = f(cb);
    bar.finish();
    return r;
}

} // namespace

// ---- list ------------------------------------------------------------------------

int cmd_list(const GlobalOptions& g, const ListOptions& o) {
    auto drives = list_drives(o.all);
    if (g.json) {
        json arr = json::array();
        for (const auto& d : drives)
            arr.push_back({{"path", d.path}, {"name", d.name}, {"vendor", d.vendor}, {"model", d.model},
                           {"bus", to_string(d.bus)}, {"size", d.size}, {"sector_size", d.sector_size},
                           {"removable", d.removable}, {"system", d.system}, {"read_only", d.read_only},
                           {"mountpoints", d.mountpoints}});
        std::cout << arr.dump(2) << "\n";
        return 0;
    }
    if (drives.empty()) {
        info(o.all ? "No drives found." : "No removable drives found. Plug one in, or use --all to show every drive.");
        return 0;
    }
    std::size_t pw = 6, mw = 5;
    for (const auto& d : drives) {
        pw = std::max(pw, d.path.size());
        mw = std::max(mw, d.display_name().size());
    }
    fmt::print("  {}\n", bold(fmt::format("{:<{}}  {:>10}  {:<7}  {:<{}}  {}", "DEVICE", pw, "SIZE", "BUS", "MODEL", mw, "STATUS")));
    for (const auto& d : drives) {
        std::string status;
        if (d.system) status = red("system");
        else if (d.read_only) status = yellow("read-only");
        else if (!d.mountpoints.empty()) {
            status = yellow("mounted ");
            for (std::size_t i = 0; i < d.mountpoints.size(); ++i)
                status += (i ? ", " : "") + d.mountpoints[i];
        } else if (d.is_candidate()) status = green("ready");
        else status = dim("fixed");
        fmt::print("  {:<{}}  {:>10}  {:<7}  {:<{}}  {}\n", d.path, pw, format_size(d.size), to_string(d.bus),
                   d.display_name(), mw, status);
    }
    return 0;
}

// ---- info ------------------------------------------------------------------------

int cmd_info(const GlobalOptions& g, const InfoOptions& o) {
    ImageInfo im = inspect_image(o.path);
    if (g.json) {
        json j{{"path", im.path}, {"size", im.file_size}, {"compression", to_string(im.compression)},
               {"kind", to_string(im.kind)}, {"notes", im.notes}, {"warnings", im.warnings}};
        if (im.iso) {
            const auto& s = *im.iso;
            j["iso"] = {{"volume_id", s.volume_id}, {"system_id", s.system_id}, {"publisher", s.publisher},
                        {"application", s.application}, {"volume_size", s.volume_size},
                        {"el_torito", s.el_torito}, {"bios_bootable", s.bios_bootable},
                        {"uefi_bootable", s.uefi_bootable}, {"efi_directory", s.has_efi_directory},
                        {"efi_loaders", s.efi_loaders}, {"joliet", s.joliet}, {"boot_loader", s.boot_loader},
                        {"windows_installer", s.windows_installer}, {"largest_file", s.largest_file}};
        }
        if (im.partition_table) j["partition_table"] = partitions_json(*im.partition_table);
        std::cout << j.dump(2) << "\n";
        return 0;
    }

    print_banner();
    field("File", bold(im.path));
    field("Size", format_size(im.file_size) + dim(fmt::format("  ({} bytes)", im.file_size)));
    field("Type", to_string(im.kind));
    if (im.compression != Compression::None) field("Compression", to_string(im.compression));
    if (im.iso) {
        const auto& s = *im.iso;
        if (!s.volume_id.empty()) field("Volume", s.volume_id);
        if (!s.publisher.empty()) field("Publisher", s.publisher);
        if (!s.application.empty()) field("Application", s.application);
        if (!s.boot_loader.empty()) field("Bootloader", s.boot_loader);
        field("BIOS boot", check_mark(s.bios_bootable));
        std::string uefi = check_mark(s.uefi_bootable || s.has_efi_directory);
        if (!s.efi_loaders.empty()) {
            std::string l;
            for (const auto& e : s.efi_loaders) l += (l.empty() ? "" : ", ") + e;
            uefi += dim("  (" + l + ")");
        }
        field("UEFI boot", uefi);
    }
    if (im.partition_table) print_partitions(*im.partition_table);
    blank();
    for (const auto& n : im.notes) success(n);
    for (const auto& w : im.warnings) warn(w);
    return 0;
}

// ---- write -----------------------------------------------------------------------

int cmd_write(const GlobalOptions& g, const WriteCmdOptions& o) {
    if (!g.quiet) print_banner();
    ImageInfo im = inspect_image(o.image);
    if (!g.quiet) {
        field("Image", bold(o.image));
        field("Size", format_size(im.file_size));
        field("Type", to_string(im.kind));
        if (im.iso && !im.iso->volume_id.empty()) field("Volume", im.iso->volume_id);
    }
    for (const auto& w : im.warnings) warn(w);
    if (im.compression != Compression::None && !compression_supported(im.compression))
        throw Error("cannot write " + o.image + ": unsupported compression");

    if (!o.expect.empty()) {
        std::string want = lower(o.expect);
        std::string algo = algorithm_for_digest(want);
        info("Checking the image's " + algo + " before writing...");
        std::string got = hash_file(o.image, algo, g.quiet);
        if (got != want) {
            error(fmt::format("checksum mismatch!\n    expected {}\n    actual   {}", want, red(got)));
            error("The download is corrupt or has been tampered with. Nothing was written.");
            return 3;
        }
        success("Checksum matches (" + algo + ")");
    }

    if (!authorize_target(o.device, "ERASE", o.policy)) return 1;

    OpenOptions oo;
    oo.write = true;
    oo.create = true;
    auto dev = BlockDevice::open(o.device, oo);

    WriteOptions wo;
    wo.block_size = static_cast<std::size_t>(require_size(o.block_size, "block size"));
    wo.verify = !o.no_verify;
    wo.hash_algorithm = o.hash == "none" ? "" : o.hash;
    wo.cancel = &cancel_flag();

    WriteResult r = with_progress(g.quiet, [&](auto& cb) { return write_image(o.image, *dev, wo, cb); });
    dev->reread_partitions();

    if (g.json) {
        std::cout << json{{"bytes_written", r.bytes_written}, {"digest", r.digest}, {"algorithm", wo.hash_algorithm},
                          {"verified", r.verified}, {"write_seconds", r.write_seconds},
                          {"verify_seconds", r.verify_seconds}}.dump(2) << "\n";
        return 0;
    }
    blank();
    success(fmt::format("Wrote {} in {} ({})", bold(format_size(r.bytes_written)), format_duration(r.write_seconds),
                        format_rate(r.write_seconds > 0 ? double(r.bytes_written) / r.write_seconds : 0)));
    if (r.verified) success(fmt::format("Verified — every byte matches the image ({})", format_duration(r.verify_seconds)));
    if (!r.digest.empty()) field(wo.hash_algorithm, dim(r.digest), 8);
    blank();
    success(bold("Done.") + " It is now safe to remove the drive.");
    return 0;
}

// ---- format ----------------------------------------------------------------------

int cmd_format(const GlobalOptions& g, const FormatOptions& o) {
    if (!g.quiet) print_banner();
    std::string fs = lower(o.fs), scheme = lower(o.scheme);
    if (fs != "fat32")
        throw Error("filesystem '" + o.fs + "' is not supported yet — available: fat32");
    if (scheme != "mbr" && scheme != "gpt" && scheme != "none")
        throw Error("partition scheme must be mbr, gpt or none");
    std::string label = normalize_fat_label(o.label);  // validate before touching the disk
    (void)label;
    std::uint32_t cluster = o.cluster_size.empty() ? 0 : static_cast<std::uint32_t>(require_size(o.cluster_size, "cluster size"));

    std::uint64_t create = o.size.empty() ? 0 : require_size(o.size, "size");
    if (!authorize_target(o.device, "ERASE", o.policy)) return 1;

    OpenOptions oo;
    oo.write = true;
    oo.create = create != 0;
    oo.create_size = create;
    auto dev = BlockDevice::open(o.device, oo);
    if (dev->size() == 0) throw Error(o.device + " has zero size — pass --size to create an image file");

    std::uint64_t offset = 0, length = dev->size() / dev->sector_size() * dev->sector_size();
    Partition part;
    if (scheme != "none") {
        LayoutOptions lo;
        lo.scheme = scheme == "gpt" ? PartitionScheme::Gpt : PartitionScheme::Mbr;
        lo.mbr_type = o.esp ? 0xEF : 0x0C;
        lo.gpt_type = o.esp ? guids::efi_system : guids::basic_data;
        lo.name = o.esp ? "EFI System" : (o.label.empty() ? "BOOTFORGE" : o.label);
        // Plan first so an impossible layout fails before anything is written.
        plan_fat32(length - 2 * MiB, dev->sector_size(), cluster);
        info(fmt::format("Creating {} partition table", bold(to_string(lo.scheme))));
        part = write_single_partition_table(*dev, lo);
        offset = part.first_lba * dev->sector_size();
        length = part.sector_count * dev->sector_size();
    } else {
        plan_fat32(length, dev->sector_size(), cluster);
    }

    Fat32Options fo;
    fo.label = o.label;
    fo.cluster_size = cluster;
    info(fmt::format("Formatting {} as {}", format_size(length), bold("FAT32")));
    ProgressBar bar(g.quiet);
    Fat32Layout L = format_fat32(*dev, offset, length, fo, [&](double f) {
        bar.update({"format", 0, 0, f});
    });
    bar.finish();
    dev->reread_partitions();

    if (g.json) {
        std::cout << json{{"scheme", scheme}, {"filesystem", "fat32"}, {"offset", offset}, {"size", length},
                          {"cluster_size", L.cluster_bytes()}, {"clusters", L.cluster_count},
                          {"volume_id", fmt::format("{:04X}-{:04X}", L.volume_id >> 16, L.volume_id & 0xFFFF)}}
                         .dump(2)
                  << "\n";
        return 0;
    }
    blank();
    field("Filesystem", "FAT32");
    field("Label", o.label.empty() ? dim("(none)") : o.label);
    field("Capacity", format_size(std::uint64_t(L.cluster_count) * L.cluster_bytes()));
    field("Cluster", format_size(L.cluster_bytes()));
    field("Volume ID", fmt::format("{:04X}-{:04X}", L.volume_id >> 16, L.volume_id & 0xFFFF));
    blank();
    success(bold("Done.") + " The drive is ready to use.");
    return 0;
}

// ---- hash ------------------------------------------------------------------------

int cmd_hash(const GlobalOptions& g, const HashOptions& o) {
    std::vector<std::string> algos;
    if (lower(o.algorithm) == "all")
        for (auto a : hash_algorithms()) algos.emplace_back(a);
    else
        algos.push_back(lower(o.algorithm));
    for (const auto& a : algos) make_hasher(a);  // validate names early

    json out = json::array();
    int status = 0;
    for (const auto& file : o.files) {
        auto dev = BlockDevice::open(file);
        std::vector<std::unique_ptr<Hasher>> hs;
        for (const auto& a : algos) hs.push_back(make_hasher(a));
        AlignedBuffer buf(4 * MiB);
        ProgressBar bar(g.quiet || g.json);
        std::uint64_t pos = 0, size = dev->size();
        while (pos < size) {
            if (cancel_flag()) throw Cancelled();
            std::size_t n = static_cast<std::size_t>(std::min<std::uint64_t>(buf.size(), size - pos));
            dev->read_at(pos, buf.data(), n);
            for (auto& h : hs) h->update(buf.data(), n);
            pos += n;
            bar.update({"hashing", pos, size, double(pos) / double(size)});
        }
        bar.finish();
        json entry{{"file", file}, {"size", size}};
        for (std::size_t i = 0; i < hs.size(); ++i) {
            std::string hex = hs[i]->finish_hex();
            entry[algos[i]] = hex;
            if (!g.json) fmt::print("{:<7} {}  {}\n", algos[i], hex, file);
            if (!o.expect.empty() && lower(o.expect) == hex) entry["match"] = true;
        }
        if (!o.expect.empty()) {
            bool match = entry.contains("match");
            if (!match) { entry["match"] = false; status = 3; }
            if (!g.json) match ? success("Checksum matches") : error("Checksum does NOT match " + o.expect);
        }
        out.push_back(entry);
    }
    if (g.json) std::cout << out.dump(2) << "\n";
    return status;
}

// ---- check -----------------------------------------------------------------------

int cmd_check(const GlobalOptions& g, const CheckOptions& o) {
    if (!g.quiet) print_banner();
    if (!authorize_target(o.device, "OVERWRITE", o.policy)) return 1;
    OpenOptions oo;
    oo.write = true;
    auto dev = BlockDevice::open(o.device, oo);

    BadBlockOptions bo;
    bo.passes = o.passes;
    bo.quick = o.quick;
    bo.block_size = static_cast<std::size_t>(require_size(o.block_size, "block size"));
    if (!o.limit.empty()) bo.limit = require_size(o.limit, "limit");
    bo.cancel = &cancel_flag();

    info(fmt::format("{} scan of {} with {} pass{}", o.quick ? "Quick (sampled)" : "Full", format_size(dev->size()),
                     o.passes, o.passes > 1 ? "es" : ""));
    BadBlockReport r = with_progress(g.quiet, [&](auto& cb) { return check_bad_blocks(*dev, bo, cb); });

    if (g.json) {
        std::cout << json{{"bytes_tested", r.bytes_tested}, {"block_size", r.block_size}, {"bad_blocks", r.bad_blocks},
                          {"read_errors", r.read_errors}, {"write_errors", r.write_errors},
                          {"corrupt_blocks", r.corrupt_blocks}, {"suspected_real_capacity", r.suspected_real_capacity},
                          {"ok", r.ok()}}.dump(2) << "\n";
        return r.ok() ? 0 : 3;
    }
    blank();
    field("Tested", format_size(r.bytes_tested));
    field("Bad blocks", r.ok() ? green("0") : red(std::to_string(r.bad_blocks.size())));
    if (!r.ok()) {
        field("Read errors", std::to_string(r.read_errors));
        field("Write errors", std::to_string(r.write_errors));
        field("Corrupted", std::to_string(r.corrupt_blocks));
        std::size_t show = std::min<std::size_t>(r.bad_blocks.size(), 8);
        for (std::size_t i = 0; i < show; ++i) fmt::print("    {} {}\n", dim("at"), r.bad_blocks[i]);
        if (r.bad_blocks.size() > show) fmt::print("    {}\n", dim(fmt::format("… and {} more", r.bad_blocks.size() - show)));
    }
    blank();
    if (r.suspected_real_capacity) {
        error(fmt::format("This looks like a {} drive: it claims {} but appears to hold only about {}.",
                          bold("FAKE-CAPACITY"), format_size(dev->size()), bold(format_size(r.suspected_real_capacity))));
    }
    if (r.ok()) success(bold("No problems found.") + " Note: the drive's previous contents have been overwritten.");
    else error("The drive has defects — do not trust it with important data.");
    return r.ok() ? 0 : 3;
}

// ---- wipe ------------------------------------------------------------------------

int cmd_wipe(const GlobalOptions& g, const WipeOptions& o) {
    if (!g.quiet) print_banner();
    if (!authorize_target(o.device, "ERASE", o.policy)) return 1;
    OpenOptions oo;
    oo.write = true;
    auto dev = BlockDevice::open(o.device, oo);
    with_progress(g.quiet, [&](auto& cb) { wipe_device(*dev, o.full, cb, &cancel_flag()); return 0; });
    success(o.full ? "Drive zeroed." : "Partition tables and filesystem signatures erased.");
    return 0;
}

} // namespace bf::cli
