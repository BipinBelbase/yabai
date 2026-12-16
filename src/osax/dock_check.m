// Read-only check of a Dock binary against the scripting-addition patterns.
// Usage: dock-check [path-to-Dock] [major.minor]
// Exit status: 0 if every pattern for that macOS version matches exactly once.

#include <Foundation/Foundation.h>
#include <CommonCrypto/CommonDigest.h>
#include <mach-o/fat.h>
#include <mach-o/loader.h>

#include "common.h"
#include "pattern_search.h"
#include "arm64_payload.m"

struct target {
    const char *name;
    const char *(*pattern)(NSOperatingSystemVersion);
};

static const struct target targets[] = {
    { "dock_spaces",      get_dock_spaces_pattern },
    { "dppm",             get_dppm_pattern },
    { "add_space",        get_add_space_pattern },
    { "remove_space",     get_remove_space_pattern },
    { "move_space",       get_move_space_pattern },
    { "set_front_window", get_set_front_window_pattern },
    { "fix_animation",    get_fix_animation_pattern },
};

// Returns the __TEXT segment of a 64-bit Mach-O slice, or NO.
static BOOL text_segment(const uint8_t *slice, uint64_t slice_size, uint64_t *fileoff, uint64_t *filesize)
{
    if (slice_size < sizeof(struct mach_header_64)) return NO;
    const struct mach_header_64 *header = (const struct mach_header_64 *) slice;
    if (header->magic != MH_MAGIC_64) return NO;

    if (header->sizeofcmds > slice_size - sizeof(struct mach_header_64)) return NO;

    const uint8_t *cursor = slice + sizeof(struct mach_header_64);
    const uint8_t *end = slice + slice_size;
    for (uint32_t i = 0; i < header->ncmds; ++i) {
        if (end - cursor < (ptrdiff_t) sizeof(struct load_command)) return NO;
        const struct load_command *command = (const struct load_command *) cursor;
        if (command->cmdsize < sizeof(struct load_command) || command->cmdsize > (uint64_t) (end - cursor)) return NO;
        if (command->cmd == LC_SEGMENT_64) {
            if (command->cmdsize < sizeof(struct segment_command_64)) return NO;
            const struct segment_command_64 *segment = (const struct segment_command_64 *) cursor;
            if (strncmp(segment->segname, "__TEXT", 16) == 0 && segment->fileoff <= slice_size && segment->filesize <= slice_size - segment->fileoff) {
                *fileoff = segment->fileoff;
                *filesize = segment->filesize;
                return YES;
            }
        }
        cursor += command->cmdsize;
    }
    return NO;
}

int main(int argc, char **argv)
{
    @autoreleasepool {
        static const char *usage = "usage: dock-check [path-to-Dock] [major.minor]\n";
        if (argc > 3) {
            fputs(usage, stderr);
            return 2;
        }

        NSString *path = argc > 1 ? @(argv[1]) : @"/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock";
        NSOperatingSystemVersion os = [[NSProcessInfo processInfo] operatingSystemVersion];
        if (argc > 2) {
            char *end = NULL;
            long major = strtol(argv[2], &end, 10);
            long minor = 0;
            BOOL valid = end != argv[2] && *end == '.' && major >= 0;
            if (valid) {
                char *rest = NULL;
                minor = strtol(end + 1, &rest, 10);
                valid = rest != end + 1 && *rest == 0 && minor >= 0;
            }
            if (!valid) {
                fputs(usage, stderr);
                return 2;
            }
            os.majorVersion = major;
            os.minorVersion = minor;
            os.patchVersion = 0;
        }

        if (!get_dock_spaces_pattern(os)) {
            fprintf(stderr, "dock-check: no patterns for macOS %ld.%ld\n", (long) os.majorVersion, (long) os.minorVersion);
            return 1;
        }

        NSData *data = [NSData dataWithContentsOfFile:path];
        if (!data) {
            fprintf(stderr, "dock-check: cannot read %s\n", path.UTF8String);
            return 2;
        }
        const uint8_t *bytes = data.bytes;

        unsigned char digest[CC_SHA256_DIGEST_LENGTH];
        CC_SHA256(bytes, (CC_LONG) data.length, digest);
        NSMutableString *sha = [NSMutableString string];
        for (int i = 0; i < CC_SHA256_DIGEST_LENGTH; ++i) [sha appendFormat:@"%02x", digest[i]];

        NSMutableString *report = [NSMutableString string];
        [report appendFormat:@"Dock: %@\nSHA256: %@\nPatterns for macOS %ld.%ld (OSAX %s)\n", path, sha, (long) os.majorVersion, (long) os.minorVersion, OSAX_VERSION];

        uint32_t magic = data.length < sizeof(struct fat_header) ? 0 : OSSwapBigToHostInt32(((const struct fat_header *) bytes)->magic);
        if (magic != FAT_MAGIC) {
            fprintf(stderr, "dock-check: %s is %s\n", path.UTF8String, magic == FAT_MAGIC_64 ? "a fat64 binary, not supported" : "not a universal binary");
            return 2;
        }

        BOOL ok = YES;
        int slices = 0;
        int checked = 0;
        uint32_t count = OSSwapBigToHostInt32(((const struct fat_header *) bytes)->nfat_arch);
        if (data.length < sizeof(struct fat_header) + (uint64_t) count * sizeof(struct fat_arch)) {
            fprintf(stderr, "dock-check: %s has a truncated fat header\n", path.UTF8String);
            return 2;
        }
        const struct fat_arch *archs = (const struct fat_arch *) (bytes + sizeof(struct fat_header));

        for (uint32_t a = 0; a < count; ++a) {
            if ((cpu_type_t) OSSwapBigToHostInt32(archs[a].cputype) != CPU_TYPE_ARM64) continue;
            uint32_t offset = OSSwapBigToHostInt32(archs[a].offset);
            uint32_t size = OSSwapBigToHostInt32(archs[a].size);
            uint32_t subtype = OSSwapBigToHostInt32(archs[a].cpusubtype);

            uint64_t text_off = 0, text_size = 0;
            if ((uint64_t) offset + size > data.length || offset % 4 != 0 || !text_segment(bytes + offset, size, &text_off, &text_size)) {
                ok = NO;
                [report appendFormat:@"\narm64 slice, cpusubtype 0x%08x: skipped (bad Mach-O header)\n", subtype];
                continue;
            }
            ++slices;

            [report appendFormat:@"\narm64 slice, cpusubtype 0x%08x, __TEXT %llu bytes\n", subtype, text_size];
            for (size_t t = 0; t < sizeof(targets) / sizeof(targets[0]); ++t) {
                const char *pattern = targets[t].pattern(os);
                if (!pattern) {
                    [report appendFormat:@"  %-17s not used on this macOS\n", targets[t].name];
                    continue;
                }
                ++checked;
                int matches = 0;
                int64_t found = pattern_find_unique(bytes + offset + text_off, text_size, pattern, &matches);
                if (found >= 0) {
                    [report appendFormat:@"  %-17s OK         0x%llx\n", targets[t].name, (unsigned long long) (text_off + found)];
                } else {
                    ok = NO;
                    [report appendFormat:@"  %-17s %s\n", targets[t].name, matches == 0 ? "NOT FOUND" : "AMBIGUOUS (2+ matches)"];
                }
            }
        }

        if (slices == 0 || checked == 0) {
            ok = NO;
            [report appendString:@"\nNo arm64 slice found.\n"];
        }

        // Space focus can find the Spaces object by class name; it needs these names.
        static const char *names[] = { "Spaces", "spacesForDisplay:", "_displaySpaces", "_currentSpace" };
        BOOL names_ok = YES;
        [report appendString:@"\nClass-name path for Space focus (no patterns):\n"];
        for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
            size_t length = strlen(names[i]) + 2;
            char needle[length];
            needle[0] = 0;
            memcpy(needle + 1, names[i], length - 1);  // "\0name\0": the exact string
            BOOL present = memmem(bytes, data.length, needle, length) != NULL;
            names_ok = names_ok && present;
            [report appendFormat:@"  %-17s %s\n", names[i], present ? "present" : "MISSING"];
        }

        [report appendFormat:@"\nResult: %s\n", ok ? "OK, every pattern matches exactly once" : "NOT OK, a pattern is missing or not unique"];
        [report appendFormat:@"Space focus by class name: %s\n", names_ok ? "names present" : "NOT AVAILABLE, a name is missing"];
        fputs(report.UTF8String, stdout);

        return ok ? 0 : 1;
    }
}
