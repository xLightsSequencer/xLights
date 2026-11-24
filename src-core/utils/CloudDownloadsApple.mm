/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#ifdef __APPLE__

#include "ExternalHooks.h"

#import <Foundation/Foundation.h>

#include <chrono>
#include <thread>

// NSURL caches resource values, so drop them before every read or a
// download that finishes is never seen.
static bool IsPendingCloudFile(NSURL* url) {
    [url removeAllCachedResourceValues];
    id status = nil;
    if (![url getResourceValue:&status forKey:NSURLUbiquitousItemDownloadingStatusKey error:nil] || status == nil) {
        return false;
    }
    return ![status isEqual:NSURLUbiquitousItemDownloadingStatusCurrent];
}

bool WaitForCloudDownloads(const std::vector<std::string>& paths, int timeoutMs) {
    @autoreleasepool {
        NSMutableArray<NSURL*>* pending = [NSMutableArray array];
        for (const auto& p : paths) {
            if (p.empty()) {
                continue;
            }
            NSString* str = [NSString stringWithUTF8String:p.c_str()];
            if (str == nil) {
                continue;
            }
            NSURL* url = [NSURL fileURLWithPath:str];
            if (IsPendingCloudFile(url)) {
                [[NSFileManager defaultManager] startDownloadingUbiquitousItemAtURL:url error:nil];
                [pending addObject:url];
            }
        }

        auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        while (pending.count > 0) {
            NSIndexSet* done = [pending indexesOfObjectsPassingTest:^BOOL(NSURL* url, NSUInteger, BOOL*) {
                return !IsPendingCloudFile(url);
            }];
            [pending removeObjectsAtIndexes:done];
            if (pending.count == 0 || std::chrono::steady_clock::now() >= deadline) {
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        return pending.count == 0;
    }
}

#endif
