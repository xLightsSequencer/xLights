#pragma once

/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// Lightweight scanner that peeks at the first few KB of an .xsq / .xml
// file to detect whether it is an xLights sequence and to extract the
// media filename.  Does NOT parse the entire file — safe to call on
// arbitrarily large files.

#include <cstdint>
#include <set>
#include <string>

struct XsqFileInfo {
    bool isSequence = false;   // true if <xsequence was found
    std::string mediaFile;     // content of <mediaFile>...</mediaFile>, empty if absent
    std::set<uint64_t> outdatedFseqs; // see SequenceFile::SetOutdatedFseqs
};

// Read at most the first ~48 KB looking for <xsequence, <mediaFile> and <outdatedFseqs>.
// Returns immediately once both are resolved or the buffer is exhausted.
XsqFileInfo ScanXsqFile(const std::string& filename);

// The content of <outdatedFseqs>: fseq ids with spaces between them.
std::set<uint64_t> ParseFseqIds(const std::string& text);
