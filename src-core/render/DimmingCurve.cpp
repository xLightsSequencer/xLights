/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "DimmingCurve.h"

#include <cmath>
#include <cstdlib>
#include <fstream>
#include <string>

#include "utils/ExternalHooks.h"
#include "utils/FloatChecks.h"

class BaseDimmingCurve : public DimmingCurve {
public:
    BaseDimmingCurve(int ch) : DimmingCurve(), channel(ch) {
        for (int x = 0; x < 256; x++) {
            data[x] = x;
            reverseData[x] = 0;
        }
    }
    virtual ~BaseDimmingCurve() {}
    
    bool isIdentity() {
        for (int x = 0; x < 256; x++) {
            if (data[x] != x) {
                return false;
            }
        }
        return true;
    }

    void fixupReverseData(std::vector<bool> &done) {
        int lastIdx = 0;
        
        for (int x = 1; x < 256; x++) {
            if (!done[x]) {
                //possibly not set, let's average between
                int origX = x;
                while (x < 256 && !done[x]) {
                    x++;
                }
                if (x < 256) {
                    int newV = reverseData[x];
                    for (int x2 = origX; x2 < x; x2++) {
                        reverseData[x2] = reverseData[lastIdx] + float(newV - reverseData[lastIdx]) * float(x2-origX) / float(x-origX);
                    }
                    lastIdx = x;
                } else {
                    for (int x2 = origX; x2 < x; x2++) {
                        reverseData[x2] = reverseData[lastIdx];
                    }
                }
            } else {
                lastIdx = x;
            }
        }
    }
    
    void apply(xlColor &c) const override {
        switch (channel) {
            case -1:
                c.green = data[c.green];
                c.blue = data[c.blue];
                c.red = data[c.red];
                break;
            case 0:
                c.red = data[c.red];
                break;
            case 1:
                c.green = data[c.green];
                break;
            case 2:
                c.blue = data[c.blue];
                break;
            case 4:
                if (c.blue == c.red && c.green == c.red) {
                    c.green = c.blue = c.red = data[c.red];
                }
                break;
        }
    }
    void reverse(xlColor &c) const override {
        switch (channel) {
            case -1:
                c.green = reverseData[c.green];
                c.blue = reverseData[c.blue];
                c.red = reverseData[c.red];
                break;
            case 0:
                c.red = reverseData[c.red];
                break;
            case 1:
                c.green = reverseData[c.green];
                break;
            case 2:
                c.blue = reverseData[c.blue];
                break;
            case 4:
                if (c.blue == c.red && c.green == c.red) {
                    c.green = c.blue = c.red = reverseData[c.red];
                }
                break;
        }
    }

    virtual bool GetChannelTables(uint8_t* r, uint8_t* g, uint8_t* b) const override {
        return FillChannelTables(data, r, g, b);
    }
    virtual bool GetReverseChannelTables(uint8_t* r, uint8_t* g, uint8_t* b) const override {
        return FillChannelTables(reverseData, r, g, b);
    }

    // apply() and reverse() differ only in the array they look up.
    bool FillChannelTables(const unsigned char* d, uint8_t* r, uint8_t* g, uint8_t* b) const {
        for (int x = 0; x < 256; x++) {
            r[x] = g[x] = b[x] = (uint8_t)x;
        }
        switch (channel) {
            case -1:
                for (int x = 0; x < 256; x++) {
                    r[x] = g[x] = b[x] = d[x];
                }
                return true;
            case 0:
                for (int x = 0; x < 256; x++) {
                    r[x] = d[x];
                }
                return true;
            case 1:
                for (int x = 0; x < 256; x++) {
                    g[x] = d[x];
                }
                return true;
            case 2:
                for (int x = 0; x < 256; x++) {
                    b[x] = d[x];
                }
                return true;
            case 4: // applies only to grey pixels: not per-channel
                return false;
        }
        return true; // any other channel value leaves the colour unchanged
    }

    int channel;
    unsigned char data[256];
    unsigned char reverseData[256];
};

class BasicDimmingCurve : public BaseDimmingCurve {
public:
    BasicDimmingCurve(int ch) : BaseDimmingCurve(ch) {
    }
    BasicDimmingCurve(int brightness, float gamma, int ch) : BaseDimmingCurve(ch) {
        if (xl::isnan(gamma)) gamma = 1.0f;
        if (gamma > 50.0) gamma = 50.0;
        init(brightness, gamma);
    }
    virtual ~BasicDimmingCurve() {}

    void init(int brightness, float gamma) {
        float maxB = brightness + 100;
        maxB /= 100.0;
        maxB *= 255.0;
        
        std::vector<bool> done(256);
        for (int x = 128; x < 256; x++) {
            float i = x;
            if (maxB == 0.0f) {
                i = 0;
            } else {
                i = maxB * pow(i / 255.0f, gamma);
            }
            if (i > 255) {
                i = 255;
            }
            if (i < 0) {
                i = 0;
            }
            data[x] = i;
            reverseData[(int)i] = x;
            done[(int)i] = true;
        }
        for (int x = 127; x >= 0; x--) {
            float i = x;
            if (maxB == 0.0f) {
                i = 0;
            } else {
                i = maxB * pow(i / 255.0f, gamma);
            }
            if (i > 255) {
                i = 255;
            }
            if (i < 0) {
                i = 0;
            }
            data[x] = i;
            reverseData[(int)i] = x;
            done[(int)i] = true;
        }
        fixupReverseData(done);
    }
};

class FileDimmingCurve : public BaseDimmingCurve {
public:
    FileDimmingCurve(const std::string &f, int ch) : BaseDimmingCurve(ch) {
        std::vector<bool> done(256);
        std::ifstream fin(f);

        std::string line;
        int count = 0;
        while (std::getline(fin, line)) {
            if (!line.empty()) {
                data[count] = (unsigned char)strtol(line.c_str(), nullptr, 10);
                if (!done[data[count]] || count > 127) {
                    reverseData[data[count]] = count;
                    done[data[count]] = true;
                }
                count++;
                if (count == 256) {
                    break;
                }
            }
        }
        fixupReverseData(done);
    }
};

class CompositeDimmingCurve : public DimmingCurve {
public:
    CompositeDimmingCurve(DimmingCurve *r, DimmingCurve *g, DimmingCurve *b) : DimmingCurve(), red(r), green(g), blue(b) {
    }
    virtual ~CompositeDimmingCurve() {
        if (red != nullptr) {
            delete red;
        }
        if (green != nullptr) {
            delete green;
        }
        if (blue != nullptr) {
            delete blue;
        }
    }
    void apply(xlColor &c) const override {
        if (red != nullptr) {
            red->apply(c);
        }
        if (green != nullptr) {
            green->apply(c);
        }
        if (blue != nullptr) {
            blue->apply(c);
        }
    }
    virtual bool GetChannelTables(uint8_t* r, uint8_t* g, uint8_t* b) const override {
        return ComposeChannelTables(false, r, g, b);
    }
    virtual bool GetReverseChannelTables(uint8_t* r, uint8_t* g, uint8_t* b) const override {
        return ComposeChannelTables(true, r, g, b);
    }
    // apply() and reverse() both run the parts in order red, green, blue;
    // compose their tables in that order.
    bool ComposeChannelTables(bool rev, uint8_t* r, uint8_t* g, uint8_t* b) const {
        for (int x = 0; x < 256; x++) {
            r[x] = g[x] = b[x] = (uint8_t)x;
        }
        for (const DimmingCurve* part : { red, green, blue }) {
            if (part == nullptr) {
                continue;
            }
            uint8_t pr[256], pg[256], pb[256];
            if (!(rev ? part->GetReverseChannelTables(pr, pg, pb) : part->GetChannelTables(pr, pg, pb))) {
                return false;
            }
            for (int x = 0; x < 256; x++) {
                r[x] = pr[r[x]];
                g[x] = pg[g[x]];
                b[x] = pb[b[x]];
            }
        }
        return true;
    }
    void reverse(xlColor &c) const override {
        if (red != nullptr) {
            red->reverse(c);
        }
        if (green != nullptr) {
            green->reverse(c);
        }
        if (blue != nullptr) {
            blue->reverse(c);
        }
    }
    DimmingCurve *red;
    DimmingCurve *green;
    DimmingCurve *blue;
};

DimmingCurve::DimmingCurve()
{
}

DimmingCurve::~DimmingCurve()
{
}

static const std::string &validate(const std::string &in, const std::string &def) {
    if (in == "") {
        return def;
    }
    return in;
}

DimmingCurve *createCurve(const std::map<std::string, std::string> &dcn, int channel = -1) {
    DimmingCurve *dc = nullptr;
    if (dcn.contains("filename")) {
        std::string fn = dcn.find("filename")->second;
        if (FileExists(fn)) {
            FileDimmingCurve *fdc = new FileDimmingCurve(fn, channel);
            if (fdc->isIdentity()) {
                delete fdc;
            } else {
                dc = fdc;
            }
        }
    } else {
        std::string gamma = dcn.contains("gamma") ? dcn.find("gamma")->second : "1.0";
        std::string brightness = dcn.contains("brightness") ? dcn.find("brightness")->second : "0";

        BasicDimmingCurve *bdc = new BasicDimmingCurve((int)strtol(validate(brightness, "0").c_str(), nullptr, 10),
                                                       (float)strtod(validate(gamma, "1.0").c_str(), nullptr),
                                                       channel);
        if (bdc->isIdentity()) {
            delete bdc;
        } else {
            dc = bdc;
        }
    }
    return dc;
}
DimmingCurve *DimmingCurve::createFromInfo(const std::map<std::string, std::map<std::string, std::string>> &info) {
    DimmingCurve *red = nullptr;
    DimmingCurve *green = nullptr;
    DimmingCurve *blue = nullptr;
    for (auto &v : info) {
        std::string name =  v.first;
        
        if ("all" == name) {
            if (red != nullptr) {
                delete red;
            }
            if (green) {
                delete green;
            }
            if (blue) {
                delete blue;
            }
            return createCurve(v.second);
        } else if ("red" == name) {
            if (red != nullptr) {
                delete red;
            }
            red = createCurve(v.second, 0);
        } else if ("green" == name) {
            if (green) {
                delete green;
            }
            green = createCurve(v.second, 1);
        } else if ("blue" == name) {
            if (blue) {
                delete blue;
            }
            blue = createCurve(v.second, 2);
        }
    }
    if (red != nullptr || blue != nullptr || green != nullptr) {
        return new CompositeDimmingCurve(red, green, blue);
    }
    return nullptr;
}

DimmingCurve *DimmingCurve::createBrightnessGamma(int brightness, float gamma) {
    BasicDimmingCurve *c = new BasicDimmingCurve(brightness, gamma, -1);
    return c;
}
DimmingCurve *DimmingCurve::createFromFile(const std::string &fileName) {
    if (FileExists(fileName)) {
        return new FileDimmingCurve(fileName, -1);
    }
    return new BasicDimmingCurve(100, 1.0, -1);
}
