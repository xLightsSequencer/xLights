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

#include "CloudDownloadStall.h"

#include <chrono>
#include <thread>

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

        CloudDownloadStallCheck stall{ std::chrono::milliseconds(startTimeoutMs), std::chrono::milliseconds(maxWaitMs) };
        const auto start = std::chrono::steady_clock::now();
        std::vector<CloudFileState> states;
        while (pending.count > 0) {
            const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
            states.clear();
            NSMutableIndexSet* done = [NSMutableIndexSet indexSet];
            for (NSUInteger i = 0; i < pending.count; ++i) {
                CloudFileState state = GetCloudFileState(pending[i]);
                if (state == CloudFileState::Local) {
                    [done addIndex:i];
                }
                states.push_back(state);
            }
            [pending removeObjectsAtIndexes:done];
            if (pending.count == 0 || stall.Stalled(states, elapsed)) {
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        return pending.count == 0;
    }
}

#endif
