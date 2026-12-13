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

enum class CloudFileState { Local, Downloading, Error, Waiting };

// Counts a file as local only when it is .current, the same rule FileExists
// (fileExistsCheckingDownload) uses, since that is what SetDir waits on.
// NSURL caches resource values, so drop them before every read or a
// download that finishes is never seen.
static CloudFileState GetCloudFileState(NSURL* url) {
    [url removeAllCachedResourceValues];
    id status = nil;
    if (![url getResourceValue:&status forKey:NSURLUbiquitousItemDownloadingStatusKey error:nil] || status == nil) {
        return CloudFileState::Local;
    }
    if ([status isEqual:NSURLUbiquitousItemDownloadingStatusCurrent]) {
        return CloudFileState::Local;
    }
    NSNumber* downloading = nil;
    [url getResourceValue:&downloading forKey:NSURLUbiquitousItemIsDownloadingKey error:nil];
    if (downloading.boolValue) {
        return CloudFileState::Downloading;
    }
    NSError* downloadError = nil;
    [url getResourceValue:&downloadError forKey:NSURLUbiquitousItemDownloadingErrorKey error:nil];
    return downloadError != nil ? CloudFileState::Error : CloudFileState::Waiting;
}

bool WaitForCloudDownloads(const std::vector<std::string>& paths, int startTimeoutMs, int maxWaitMs) {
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
            if (GetCloudFileState(url) != CloudFileState::Local) {
                [[NSFileManager defaultManager] startDownloadingUbiquitousItemAtURL:url error:nil];
                [pending addObject:url];
            }
        }

        // Providers drop a downloaded file in place all at once, so a healthy
        // download shows no progress; only one that never starts or errors is stalled.
        const auto start = std::chrono::steady_clock::now();
        const auto startDeadline = start + std::chrono::milliseconds(startTimeoutMs);
        const auto maxDeadline = start + std::chrono::milliseconds(maxWaitMs);
        static constexpr auto errorGrace = std::chrono::seconds(1);
        NSMutableSet<NSURL*>* started = [NSMutableSet set];
        while (pending.count > 0) {
            bool stalled = false;
            const auto now = std::chrono::steady_clock::now();
            NSMutableIndexSet* done = [NSMutableIndexSet indexSet];
            for (NSUInteger i = 0; i < pending.count; ++i) {
                switch (GetCloudFileState(pending[i])) {
                case CloudFileState::Local:
                    [done addIndex:i];
                    break;
                case CloudFileState::Downloading:
                    [started addObject:pending[i]];
                    break;
                case CloudFileState::Error:
                    stalled = stalled || now - start >= errorGrace;
                    break;
                case CloudFileState::Waiting:
                    stalled = stalled || (![started containsObject:pending[i]] && now >= startDeadline);
                    break;
                }
            }
            [pending removeObjectsAtIndexes:done];
            if (pending.count == 0 || stalled || now >= maxDeadline) {
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        return pending.count == 0;
    }
}

#endif
