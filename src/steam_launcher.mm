#import <Foundation/Foundation.h>
#include <mach-o/dyld.h>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>
#include <vector>

static std::string GetExecutableDir() {
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::string buf(size, '\0');
    if (_NSGetExecutablePath(&buf[0], &size) != 0) {
        return ".";
    }
    char resolved[PATH_MAX];
    if (realpath(buf.c_str(), resolved)) {
        std::string full(resolved);
        auto slash = full.rfind('/');
        if (slash != std::string::npos) {
            return full.substr(0, slash);
        }
    }
    return ".";
}

static void LogLauncher(const std::string& msg) {
    @autoreleasepool {
        NSArray<NSString*>* paths = NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES);
        NSString* dir = [(paths.firstObject ?: NSTemporaryDirectory()) stringByAppendingPathComponent:@"DiscoMultiLang"];
        [[NSFileManager defaultManager] createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil];
        std::string logPath = std::string([[dir stringByAppendingPathComponent:@"launcher.log"] UTF8String]);
        FILE* f = fopen(logPath.c_str(), "a");
        if (f) {
            fprintf(f, "%s\n", msg.c_str());
            fclose(f);
        }
    }
}

static std::string ResolveBundleExecutable(const std::string& path) {
    @autoreleasepool {
        NSString* nsPath = [NSString stringWithUTF8String:path.c_str()];
        BOOL isDir = NO;
        if ([[NSFileManager defaultManager] fileExistsAtPath:nsPath isDirectory:&isDir] && isDir &&
            [nsPath.pathExtension caseInsensitiveCompare:@"app"] == NSOrderedSame) {
            NSBundle* bundle = [NSBundle bundleWithPath:nsPath];
            NSString* execPath = bundle.executablePath;
            if (execPath.length > 0) {
                return std::string([execPath UTF8String]);
            }
            return path + "/Contents/MacOS/Disco Elysium";
        }
        return path;
    }
}

int main(int argc, char* argv[]) {
    std::string dir = GetExecutableDir();
    std::string dylib = dir + "/libDiscoMultiLang.dylib";

    const char* existing = getenv("DYLD_INSERT_LIBRARIES");
    std::string newVal;
    if (existing && existing[0] != '\0') {
        if (strstr(existing, dylib.c_str()) != nullptr) {
            newVal = existing;
        } else {
            newVal = std::string(existing) + ":" + dylib;
        }
    } else {
        newVal = dylib;
    }
    setenv("DYLD_INSERT_LIBRARIES", newVal.c_str(), 1);

    std::vector<std::string> args;
    if (argc >= 2) {
        args.push_back(ResolveBundleExecutable(argv[1]));
        for (int i = 2; i < argc; ++i) {
            args.push_back(argv[i]);
        }
    } else {
        const char* home = getenv("HOME");
        std::string defaultBin = std::string(home ? home : "") +
            "/Library/Application Support/Steam/steamapps/common/Disco Elysium/disco.app/Contents/MacOS/Disco Elysium";
        args.push_back(defaultBin);
    }

    std::string logLine = "[launcher] DYLD_INSERT_LIBRARIES=" + newVal + " | exec:";
    for (const auto& a : args) {
        logLine += " [" + a + "]";
    }
    LogLauncher(logLine);

    std::vector<char*> cArgs;
    cArgs.reserve(args.size() + 1);
    for (auto& a : args) {
        cArgs.push_back(const_cast<char*>(a.c_str()));
    }
    cArgs.push_back(nullptr);

    execvp(cArgs[0], cArgs.data());
    LogLauncher(std::string("[launcher] execvp failed: ") + strerror(errno));
    return 127;
}
