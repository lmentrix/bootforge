// Minimal "flash an image" program built on libbootforge.
//   flash <image> <device>
#include <bootforge/bootforge.hpp>

#include <cstdio>

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: %s <image> <device>\n", argv[0]);
        return 2;
    }
    try {
        bf::ImageInfo info = bf::inspect_image(argv[1]);
        std::printf("%s: %s\n", argv[1], bf::to_string(info.kind));
        for (const auto& w : info.warnings) std::printf("warning: %s\n", w.c_str());

        bf::OpenOptions open;
        open.write = true;
        open.create = true;  // allow writing to an image file too
        auto device = bf::BlockDevice::open(argv[2], open);

        bf::WriteOptions options;  // 4 MiB blocks, verify, SHA-256
        bf::WriteResult r = bf::write_image(argv[1], *device, options, [](const bf::Progress& p) {
            std::fprintf(stderr, "\r%-6s %5.1f%%", p.phase.c_str(), p.fraction * 100);
        });
        std::printf("\nwrote %s, verified=%s, sha256=%s\n", bf::format_size(r.bytes_written).c_str(),
                    r.verified ? "yes" : "no", r.digest.c_str());
        return 0;
    } catch (const bf::Error& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
}
