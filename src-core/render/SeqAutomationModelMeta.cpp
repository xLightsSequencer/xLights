/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "SeqAutomationModelMeta.h"

#include <map>

namespace SeqAuto {

namespace {

using Choices = std::vector<std::pair<std::string, std::string>>;

// A fluent builder for one attribute.
struct A {
    ModelAttrMeta m;
    A(const char* key, const char* label, const char* type, const char* desc) {
        m.key = key;
        m.label = label;
        m.type = type;
        m.description = desc;
    }
    A Range(double lo, double hi) const {
        A c = *this;
        c.m.hasRange = true;
        c.m.min = lo;
        c.m.max = hi;
        return c;
    }
    A Unit(const char* u) const {
        A c = *this;
        c.m.units = u;
        return c;
    }
    A Opt() const {
        A c = *this;
        c.m.optional = true;
        return c;
    }
    A Sec(const char* s) const {
        A c = *this;
        c.m.section = s;
        return c;
    }
    A Of(Choices ch) const {
        A c = *this;
        c.m.choices = std::move(ch);
        return c;
    }
    operator ModelAttrMeta() const { return m; }
};

A Int(const char* k, const char* l, const char* d) { return A(k, l, "int", d); }
A Flt(const char* k, const char* l, const char* d) { return A(k, l, "float", d); }
A Bool(const char* k, const char* l, const char* d) { return A(k, l, "bool", d); }
A Str(const char* k, const char* l, const char* d) { return A(k, l, "string", d); }
A Col(const char* k, const char* l, const char* d) { return A(k, l, "color", d); }
A File(const char* k, const char* l, const char* d) { return A(k, l, "file", d); }
A Enum(const char* k, const char* l, const char* d, Choices ch) { return A(k, l, "enum", d).Of(std::move(ch)); }

using List = std::vector<ModelAttrMeta>;

void Add(List& to, std::initializer_list<ModelAttrMeta> more) { to.insert(to.end(), more.begin(), more.end()); }

// ---- locations ----------------------------------------------------------------

void LocBoxed(List& l) {
    Add(l, { Flt("WorldPosX", "Position X", "Layout position of the model's centre, x (world units). WorldPos is the middle of the model's box, the point it rotates about.").Sec("location"),
             Flt("WorldPosY", "Position Y", "Layout position of the centre, y (up).").Sec("location"),
             Flt("WorldPosZ", "Position Z", "Layout position of the centre, z (depth, toward the viewer).").Sec("location"),
             Flt("ScaleX", "Scale X", "World units per light-grid step across; size.width = scale x grid width.").Sec("location"),
             Flt("ScaleY", "Scale Y", "World units per light-grid step up; size.height = scale x grid height.").Sec("location"),
             Flt("ScaleZ", "Scale Z", "World units per step in depth (models without depth ignore it).").Sec("location"),
             Flt("RotateX", "Rotate X", "Rotation about x in degrees (-180..180).").Sec("location").Unit("degrees"),
             Flt("RotateY", "Rotate Y", "Rotation about y in degrees.").Sec("location").Unit("degrees"),
             Flt("RotateZ", "Rotate Z", "Rotation about z in degrees.").Sec("location").Unit("degrees") });
}

void LocTwoPoint(List& l) {
    Add(l, { Flt("WorldPosX", "Start X", "World position of the model's first end (start), x.").Sec("location"),
             Flt("WorldPosY", "Start Y", "World position of the start, y (up).").Sec("location"),
             Flt("WorldPosZ", "Start Z", "World position of the start, z (depth).").Sec("location"),
             Flt("X2", "End dX", "The far end, as an offset from the start, x.").Sec("location"),
             Flt("Y2", "End dY", "The far end, as an offset from the start, y.").Sec("location"),
             Flt("Z2", "End dZ", "The far end, as an offset from the start, z.").Sec("location") });
}

void LocThreePoint(List& l, bool angle) {
    LocTwoPoint(l);
    Add(l, { Flt("RotateX", "Roll", "Roll about the line between the two ends, degrees.").Sec("location").Unit("degrees"),
             Flt("Height", "Height", "How far the model rises (or, negative, hangs) from the line between its ends, as a fraction of the span.").Sec("location"),
             Flt("Shear", "Shear", "Shear of the shape.").Sec("location") });
    if (angle) Add(l, { Int("Angle", "Tilt angle", "Tilt of the shape in degrees (-180..180).").Sec("location").Range(-180, 180).Unit("degrees") });
}

void LocPoly(List& l) {
    Add(l, { Flt("WorldPosX", "Position X", "World position of the first point, x; the other points are relative to it.").Sec("location"),
             Flt("WorldPosY", "Position Y", "World position of the first point, y.").Sec("location"),
             Flt("WorldPosZ", "Position Z", "World position of the first point, z.").Sec("location"),
             Flt("ScaleX", "Scale X", "Multiplies the point offsets in x (1 when absent).").Sec("location").Opt(),
             Flt("ScaleY", "Scale Y", "Multiplies the point offsets in y (1 when absent).").Sec("location").Opt(),
             Flt("ScaleZ", "Scale Z", "Multiplies the point offsets in z (1 when absent).").Sec("location").Opt(),
             Int("NumPoints", "Points", "How many points the line has.").Sec("location").Range(2, 100),
             Str("PointData", "Point data", "x,y,z offsets of every point, in order, divided by the scale.").Sec("location") });
}

// Dir and StartSide: what they mean differs by type, so each type words them.
A Dir(const char* desc) {
    return Enum("Dir", "Direction", desc, { { "L", "L" }, { "R", "R" } }).Sec("start");
}
A Side(const char* desc) {
    return Enum("StartSide", "Start side", desc, { { "B", "B (bottom)" }, { "T", "T (top)" } }).Sec("start");
}

const Choices kLR = { { "L", "L" }, { "R", "R" } };

// ---- common -------------------------------------------------------------------

List BuildCommon() {
    List c;
    Add(c, {
        Enum("StringType", "String Type",
             "What the lights are: the colour order of 3-channel pixels (\"RGB Nodes\" is the usual), 4-channel RGBW or WRGB nodes, "
             "or single-channel lights (\"Single Color White\", \"Single Color Red\", \"Single Color Custom\", \"Single Color Intensity\"...). "
             "It decides the channels per node: 3 for the RGB-order types, 4 for the W types and \"4 Channel ...\", 1 for the single-colour types. "
             "Changing it changes the model's channel count.",
             { { "RGB Nodes", "RGB Nodes" }, { "RBG Nodes", "RBG Nodes" }, { "GBR Nodes", "GBR Nodes" }, { "GRB Nodes", "GRB Nodes" }, { "BRG Nodes", "BRG Nodes" }, { "BGR Nodes", "BGR Nodes" },
               { "Node Single Color", "Node Single Color (individually controlled single-colour lights, uncommon)" }, { "3 Channel RGB", "3 Channel RGB (three channels per string)" },
               { "4 Channel RGBW", "4 Channel RGBW" }, { "4 Channel WRGB", "4 Channel WRGB" }, { "Strobes", "Strobes" }, { "Single Color Red", "Single Color Red" }, { "Single Color Green", "Single Color Green" }, { "Single Color Blue", "Single Color Blue" },
               { "Single Color White", "Single Color White" }, { "Single Color Custom", "Single Color Custom (colour from CustomColor)" },
               { "Single Color Intensity", "Single Color Intensity" }, { "Superstring", "Superstring" }, { "WRGB Nodes", "WRGB Nodes" }, { "WRBG Nodes", "WRBG Nodes" },
               { "WGBR Nodes", "WGBR Nodes" }, { "WGRB Nodes", "WGRB Nodes" }, { "WBRG Nodes", "WBRG Nodes" }, { "WBGR Nodes", "WBGR Nodes" }, { "RGBW Nodes", "RGBW Nodes" },
               { "RBGW Nodes", "RBGW Nodes" }, { "GBRW Nodes", "GBRW Nodes" }, { "GRBW Nodes", "GRBW Nodes" }, { "BRGW Nodes", "BRGW Nodes" }, { "BGRW Nodes", "BGRW Nodes" },
               { "RGBWW Nodes", "RGBWW Nodes" } })
            .Sec("common"),
        Col("CustomColor", "Custom colour", "The colour of the lights for the single-colour string types that use a custom colour (#rrggbb).").Opt().Sec("common"),
        Enum("RGBWHandling", "RGBW Color Handling", "How colour is turned into the white channel of 4-channel nodes. Only written for models with more than 3 channels per node.",
             { { "R=G=B -> W", "R=G=B -> W" }, { "RGB Only", "RGB Only" }, { "White Only", "White Only" }, { "Advanced", "Advanced" }, { "White On All", "White On All" } })
            .Opt().Sec("common"),
        Enum("Antialias", "Pixel Style", "How a light is drawn in the layout and previews. The attribute is called Antialias but holds the pixel style's number.",
             { { "0", "Square" }, { "1", "Smooth" }, { "2", "Solid Circle" }, { "3", "Blended Circle" } })
            .Sec("common"),
        Int("PixelSize", "Pixel Size", "Drawn size of a light in the layout previews. Display only.").Range(1, 300).Sec("common"),
        Int("Transparency", "Transparency", "How opaque the model is drawn in the layout, 0 (opaque) to 100. Display only.").Range(0, 100).Unit("percent").Sec("common"),
        Int("BlackTransparency", "Black Transparency", "How transparent the unlit (black) lights are drawn, 0..100. Display only.").Range(0, 100).Unit("percent").Opt().Sec("common"),
        Str("StartChannel", "Start Channel",
            "Where the model's channels start. A number (\"1\", counted across all outputs), \"#universe:channel\" or \"#ip:universe:channel\", "
            "\"!controller:channel\", \">model:channel\" (after another model; \">Model:1\" follows its end) or \"@model:channel\" (relative to another model's start). "
            "The wiring commands (setModelWiring) are the safer way to place a model on a controller port.")
            .Sec("common"),
        Str("Controller", "Controller",
            "The controller that supplies the start channel: its name, \"Use Start Channel\" (the start channel decides) or \"No Controller\". "
            "Prefer setModelWiring, which keeps port, protocol and start channel consistent.")
            .Sec("common"),
        Str("LayoutGroup", "Preview", "The layout preview (layout group) the model is drawn in; \"Default\" is the house preview, \"All Previews\" shows it in all of them.").Sec("common"),
        Str("Description", "Description", "Free text kept with the model.").Opt().Sec("common"),
        Col("TagColour", "Tag Colour", "A colour for the model in the model list (#rrggbb).").Opt().Sec("common"),
        Col("SuperStringColour0", "Superstring Colour 1", "With string type Superstring, each node has one channel per colour; this is the first channel's colour (#rrggbb). SuperStringColour1, SuperStringColour2... are the next ones, without gaps; how many there are is the channels per node.").Opt().Sec("common"),
        Str("ModelChain", "Model Chain", "\">OtherModel\": this model's lights are wired on from the end of that model (for controllers that chain).").Opt().Sec("common"),
        Str("ShadowModelFor", "Shadow Model For", "The name of a model this one stands in for (it shows the other's effects without owning channels).").Opt().Sec("common"),
        Str("MotionParent", "Motion Parent", "A DMX model whose motion this model follows.").Opt().Sec("common"),
        Str("MotionParentPart", "Motion Part", "Which part of the motion parent to follow.").Opt().Sec("common"),
        Str("NodeNames", "Node names", "Comma-separated names for the nodes, in node order (DMX models: one per channel).").Opt().Sec("common"),
        Str("StrandNames", "Strand names", "Comma-separated names for the strands.").Opt().Sec("common"),
        Str("PixelType", "Pixel type", "A note on the kind of pixel (for the model's record, e.g. a part number).").Opt().Sec("common"),
        Str("PixelSpacing", "Pixel spacing", "A note on the pixel spacing (for the model's record).").Opt().Sec("common"),
        Str("PixelCount", "Pixel count note", "A note on the pixel count (for the model's record).").Opt().Sec("common"),
        Bool("Advanced", "Individual start channels", "1 when each string has its own start channel (attributes String1, String2...).").Opt().Sec("common"),
        Bool("Locked", "Locked", "A locked model can't be moved or resized by setModelLocation. Remove it to unlock.").Opt().Sec("common"),
        Bool("Active", "Active", "0 hides the model in the layout (it keeps its channels).").Opt().Sec("common"),
    });
    return c;
}

// ---- type notes ---------------------------------------------------------------

const char* const kBoxNote =
    "A boxed location: center is the middle of the model's box, the point it rotates about; size is the box in world units "
    "(scale is world units per light-grid step). getModelInfo bounds gives the extent the lights actually cover.";

ModelTypeMeta MakeArches() {
    ModelTypeMeta t{ "Arches", "threePoint",
                     "A three-point location: start and end are the two feet of the arches on the ground line; the arches rise above the line between them "
                     "(by about span x Height / 2). All arches of the model share those feet; with several arches they sit one behind the other. "
                     "getModelInfo bounds gives the actual extent.",
                     { "NumArches arches, each NodesPerArch nodes. Layered arches (LayerSizes set) are concentric: the comma list gives the nodes in each layer and NumArches/NodesPerArch are ignored." },
                     {} };
    Add(t.attributes, { Int("NumArches", "# Arches", "How many arches (not used when LayerSizes is set).").Range(1, 100),
                        Int("NodesPerArch", "Nodes Per Arch", "Nodes in each arch.").Range(1, 10000),
                        Int("LightsPerNode", "Lights Per Node", "Physical lights per pixel node (a node of several lights counts as one).").Range(1, 250),
                        Int("Arc", "Arc Degrees", "How much of a circle each arch covers, 1..180 (180 is a half circle).").Range(1, 180).Unit("degrees"),
                        Int("Hollow", "Hollow %", "Layered arches: the inner hollow as a percentage, 0..95.").Range(0, 95).Unit("percent"),
                        Bool("ZigZag", "Zig-Zag Layers", "Layered arches: alternate layers run in alternate directions."),
                        Str("LayerSizes", "Layer sizes", "Comma-separated node counts, one per layer, for layered arches. Empty for ordinary arches."),
                        Int("Gap", "Gap Between Arches", "Gap between arches in layout units (0..500).").Range(0, 500).Opt(),
                        Dir("L: numbering starts at the green-square end of the arches (the model's start); R: at the blue-square end. Layered arches also use StartSide: L+T Green Inside, L+B Green Outside, R+T Blue Inside, R+B Blue Outside."),
                        Side("Layered arches only: T numbers from the inside layer first, B from the outside.") });
    LocThreePoint(t.attributes, true);
    return t;
}

ModelTypeMeta MakeCandyCanes() {
    ModelTypeMeta t{ "Candy Canes", "threePoint",
                     "A three-point location: start and end are the two ends along the ground line; the canes stand on that line. Canes are laid out side by side along it. getModelInfo bounds gives the actual extent.",
                     { "NumCanes canes, each NodesPerCane nodes. With Sticks the canes are straight sticks instead." }, {} };
    Add(t.attributes, { Int("NumCanes", "# Canes", "How many canes.").Range(1, 20),
                        Int("NodesPerCane", "Nodes Per Cane", "Nodes in each cane.").Range(1, 250),
                        Int("LightsPerNode", "Lights Per Node", "Physical lights per pixel node.").Range(1, 250),
                        Flt("CandyCaneHeight", "Height", "Vertical stretch of the canes: each light sits this times the layout height factor above the one before (2 decimals; default 1)."),
                        Bool("CandyCaneReverse", "Reverse", "The hook curves to the other side (not for sticks)."),
                        Bool("CandyCaneSticks", "Sticks", "Straight sticks instead of curved canes."),
                        Bool("AlternateNodes", "Alternate Nodes", "Each cane is wired up one side and back down the other: the first half of its nodes take every other row going up, the second half the rows in between."),
                        Dir("L: the first string's channels go to the first cane at the left of the buffer; R: the order of the canes is reversed (the first string's channels go to the last cane). It does not change the direction within a cane."),
                        Side("Not used by candy canes.") });
    LocThreePoint(t.attributes, true);
    return t;
}

ModelTypeMeta MakeChannelBlock() {
    ModelTypeMeta t{ "Channel Block", "twoPoint",
                     "A two-point location: start and end are the two ends of the row of channels (the first channel at the start). Useful for dimmer or relay channels with no pixels.",
                     { "Each channel is one node of one channel; channel colours are only for drawing in the layout. The buffer is one row (no Single Line style)." }, {} };
    Add(t.attributes, { Int("NumChannels", "# Channels", "How many channels the block has (1..128).").Range(1, 128),
                        Col("ChannelProperties.ChannelColor1", "Channel 1 colour", "Colour channel 1 is drawn in; ChannelProperties.ChannelColorN for channel N. A name (white, red...) or #rrggbb.").Opt(),
                        Dir("L: channel 1 at the start end; R: at the other end."),
                        Side("Unused by channel blocks.") });
    LocTwoPoint(t.attributes);
    return t;
}

ModelTypeMeta MakeCircle() {
    ModelTypeMeta t{ "Circle", "boxed", kBoxNote,
                     { "NumStrings strings of NodesPerString nodes. With LayerSizes the circle is made of concentric rings, one per entry." }, {} };
    Add(t.attributes, { Int("NumStrings", "# Strings", "Typically the number of controller connections for the prop.").Range(1, 100),
                        Int("NodesPerString", "Nodes/String", "Nodes in each string; the total lights of the circle.").Range(1, 2000),
                        Int("centerPercent", "Center %", "Size of the empty middle as a percentage of the radius (concentric rings).").Range(0, 100).Unit("percent"),
                        Str("LayerSizes", "Layer sizes", "Comma-separated node counts, one per concentric ring."),
                        Bool("InsideOut", "Inside out", "Numbers rings from the inside out (the editor's Inner starts)."),
                        Dir("Start direction: L is clockwise (CW), R is counter-clockwise (CCW)."),
                        Side("T: numbering starts at the top; B: at the bottom.") });
    LocBoxed(t.attributes);
    return t;
}

ModelTypeMeta MakeCube() {
    ModelTypeMeta t{ "Cube", "boxed", kBoxNote,
                     { "A 3D grid of lights, CubeWidth x CubeHeight x CubeDepth. CubeShape 1 makes a cylinder (CubeWidth becomes the circumference, CubeDepth the layers). "
                       "Its buffer styles flatten the 3D grid in different ways." },
                     {} };
    Add(t.attributes, { Enum("CubeShape", "Shape", "Cube or cylinder.", { { "0", "Cube" }, { "1", "Cylinder" } }),
                        Int("CubeWidth", "Width", "Lights across (cylinder: circumference).").Range(1, 100),
                        Int("CubeHeight", "Height", "Lights up.").Range(1, 100),
                        Int("CubeDepth", "Depth", "Lights deep (cylinder: layers).").Range(1, 100),
                        Int("CubeHollow", "Hollow %", "Cylinder: inner hollow radius as a percentage of the outer, 0 (solid) to 99.").Range(0, 99).Unit("percent"),
                        Enum("CubeRowOffset", "Row Offset", "Cylinder: how rows are offset around the circumference.", { { "0", "None" }, { "1", "Positive" }, { "2", "Negative" } }),
                        Enum("Start", "Starting Location", "The corner the first light is at.",
                             { { "Front Bottom Left", "Front Bottom Left" }, { "Front Bottom Right", "Front Bottom Right" }, { "Front Top Left", "Front Top Left" }, { "Front Top Right", "Front Top Right" },
                               { "Back Bottom Left", "Back Bottom Left" }, { "Back Bottom Right", "Back Bottom Right" }, { "Back Top Left", "Back Top Left" }, { "Back Top Right", "Back Top Right" } }),
                        Enum("Style", "Direction", "The axis strings run along.",
                             { { "Vertical Front/Back", "Vertical Front/Back" }, { "Vertical Left/Right", "Vertical Left/Right" }, { "Horizontal Front/Back", "Horizontal Front/Back" },
                               { "Horizontal Left/Right", "Horizontal Left/Right" }, { "Stacked Front/Back", "Stacked Front/Back" }, { "Stacked Left/Right", "Stacked Left/Right" } }),
                        Enum("StrandPerLine", "Strand Style", "How each line of the cube is wired.", { { "Zig Zag", "Zig Zag" }, { "No Zig Zag", "No Zig Zag" }, { "Aternate Pixel", "Alternate Pixel (spelled so in the file)" } }),
                        Bool("StrandPerLayer", "Layers All Start in Same Place", "Every layer starts at the same corner instead of alternating."),
                        Int("Strings", "# Strings", "Typically the number of controller connections.").Range(1, 1000),
                        Dir("Left/right start; the editor's Starting Location sets it."),
                        Side("Bottom/top start; the editor's Starting Location sets it.") });
    LocBoxed(t.attributes);
    return t;
}

ModelTypeMeta MakeCustom() {
    ModelTypeMeta t{ "Custom", "boxed", kBoxNote,
                     { "Any shape drawn on a grid: CustomModel holds the grid (rows separated by ';', cells by ',', each cell the node number or empty; layers separated by '|'). "
                       "A new model's grid is a single placeholder; edit the grid in the desktop editor, or write the whole CustomModel string with setLayoutAttributes.",
                       "The grid is CustomWidth x CustomHeight x Depth cells." },
                     {} };
    Add(t.attributes, { Str("CustomModel", "Model Data", "The grid of node numbers (see the type notes). Large models are stored compressed as CustomModelCompressed, which this describes too.")
                            .Opt(),
                        Int("CustomWidth", "Width", "Grid columns.").Range(1, 1000),
                        Int("CustomHeight", "Height", "Grid rows.").Range(1, 1000),
                        Int("Depth", "Depth", "Grid layers (1 for a flat model).").Range(1, 1000),
                        Int("CustomStrings", "# Strings", "Typically the number of controller connections. Present only when the model has individual start nodes (String attributes then give each string's first node).").Range(1, 100).Opt(),
                        File("CustomBkgImage", "Background image", "A picture shown behind the grid in the editor.").Opt(),
                        Int("CustomBkgScale", "Background scale %", "Scale of the background picture as a percentage of the model size.").Range(10, 500).Unit("percent").Opt(),
                        Int("CustomBkgBrightness", "Background brightness %", "0 black to 100 full.").Range(0, 100).Unit("percent").Opt(),
                        Int("CustomBkgTransparency", "Background transparency %", "0 opaque to 100 invisible.").Range(0, 100).Unit("percent").Opt(),
                        Dir("Unused by custom models."),
                        Side("Unused by custom models.") });
    LocBoxed(t.attributes);
    return t;
}

ModelTypeMeta MakeIcicles() {
    ModelTypeMeta t{ "Icicles", "threePoint",
                     "A three-point location: start and end are the two ends of the line the icicles hang from; the drops hang below it (Height is negative).",
                     { "Each string is a line of drops; DropPattern lists drop lengths in nodes and repeats. Nodes run down each drop from the top." }, {} };
    Add(t.attributes, { Int("NumStrings", "# Strings", "Typically the number of controller connections.").Range(1, 100),
                        Int("NodesPerString", "Nodes/String", "Nodes in each string.").Range(1, 2000),
                        Str("DropPattern", "Drop Pattern", "Comma-separated drop lengths in nodes (digits, commas and '-'), repeated along the line, for example 3,4,5,4."),
                        Bool("AlternateNodes", "Alternate Nodes", "Each drop is wired down one side and back up: the first half of its nodes take every other row going down, the second half the rows in between."),
                        Dir("L: drops are numbered left to right across the buffer; R: right to left."),
                        Side("Not used by icicles.") });
    LocThreePoint(t.attributes, true);
    return t;
}

ModelTypeMeta MakeImage() {
    ModelTypeMeta t{ "Image", "boxed", kBoxNote,
                     { "A picture drawn in the layout. It has no lights and no channels (a separate model per picture); effects can't target it usefully." }, {} };
    Add(t.attributes, { File("Image", "Image", "The picture file (a show or media folder path; embedded media is not supported here)."),
                        Int("OffBrightness", "Off Brightness", "How bright the picture is when unlit, 0..200 percent.").Range(0, 200).Unit("percent"),
                        Bool("WhiteAsAlpha", "Read White As Alpha", "Treat white in the picture as transparent."),
                        Dir("Unused."), Side("Unused.") });
    LocBoxed(t.attributes);
    return t;
}

ModelTypeMeta MakeLabel() {
    ModelTypeMeta t{ "Label", "boxed", kBoxNote, { "A text label drawn in the layout. No lights and no channels." }, {} };
    Add(t.attributes, { Str("LabelText", "Label Text", "The text."),
                        Int("LabelFontSize", "Font Size", "Text size in points.").Range(8, 40),
                        Col("LabelTextColor", "Text Color", "The text colour (#rrggbb)."),
                        Dir("Unused."), Side("Unused.") });
    LocBoxed(t.attributes);
    return t;
}

ModelTypeMeta MakeMatrix() {
    ModelTypeMeta t{ "Matrix", "boxed", kBoxNote,
                     { "NumStrings strings of NodesPerString nodes folded into StrandsPerString strands each. Vertical false: strings run across (the matrix is NodesPerString wide, NumStrings high); "
                       "Vertical true: strings run up (NumStrings wide, NodesPerString high). Default buffer is that grid." },
                     {} };
    Add(t.attributes, { Int("NumStrings", "# Strings", "Typically the number of controller connections. This is also the height of a horizontal matrix.").Range(1, 10000),
                        Int("NodesPerString", "Nodes/String", "Typically the pixels per string. This is also the width of a horizontal matrix.").Range(1, 10000),
                        Int("StrandsPerString", "Strands/String", "How many times each string folds (zig-zags). Must divide NodesPerString evenly.").Range(1, 2500),
                        Bool("Vertical", "Vertical", "false: horizontal strings; true: vertical strings (the editor's Direction)."),
                        Bool("NoZig", "Don't Zig Zag", "Every strand runs the same way instead of alternating."),
                        Bool("AlternateNodes", "Alternate Nodes", "Alternate nodes (every other node on the other strand)."),
                        Int("LowDefinition", "Low Definition Factor", "Draw only 1 in this many... a percentage: 100 is full detail, lower thins the lights drawn in the layout.").Range(1, 100).Unit("percent").Opt(),
                        Dir("Vertical false (strands are rows): L makes the first strand run left to right, R right to left. Vertical true (strands are columns): L puts the first strand at the left, R at the right. Unless NoZig, alternate strands run the opposite way."),
                        Side("Vertical false: B puts the first strand in the bottom row, T in the top row. Vertical true: B makes each strand start at the bottom, T at the top. Dir + StartSide are the editor's Starting Location: Top Left = L+T, Top Right = R+T, Bottom Left = L+B, Bottom Right = R+B.") });
    LocBoxed(t.attributes);
    return t;
}

ModelTypeMeta MakeMultiPoint() {
    ModelTypeMeta t{ "MultiPoint", "polyPoint",
                     "A poly-point location: points are world positions in order, lights are spread along the path through them; center is the middle of the box the points span.",
                     { "Lights are spread over MultiStrings strings; each point is a light's place when NumPoints equals the light count (the editor's # Lights)." }, {} };
    Add(t.attributes, { Int("MultiStrings", "Strings", "Typically the number of controller connections (1..48).").Range(1, 48),
                        Flt("ModelHeight", "Height", "Vertical extent factor for the model's box (2 decimals)."),
                        Dir("L: numbering follows the points in order; R: reverse."),
                        Side("Unused.") });
    LocPoly(t.attributes);
    return t;
}

ModelTypeMeta MakePolyLine() {
    ModelTypeMeta t{ "Poly Line", "polyPoint",
                     "A poly-point location: points are world positions in order and the lights run along the path through them; center is the middle of the box the points span.",
                     { "NodesPerString is the total light count of the line. The line is broken into segments between its points; its corners can lead or trail. The extra buffer style 'Line Segments' gives one row per segment." }, {} };
    Add(t.attributes, { Int("PolyStrings", "Strings", "Typically the number of controller connections (1..48).").Range(1, 48),
                        Int("NodesPerString", "# Nodes", "Total nodes on the line.").Range(1, 10000),
                        Int("LightsPerNode", "Lights/Node", "Physical lights per node.").Range(1, 300),
                        Str("DropPattern", "Drop Pattern", "Comma-separated drop lengths in nodes, repeated along the line: positive lengths hang down like icicles, negative ones stand up like sticks (a length of 1 is no drop); \"1\" for none."),
                        Bool("AlternateNodes", "Alternate Drop Nodes", "Alternate nodes."),
                        Flt("ModelHeight", "Height", "Vertical extent factor for the model's box (2 decimals)."),
                        Str("Corner1", "Corner 1", "How the corner after the first segment is formed: Leading Segment, Trailing Segment or Neither. Corner2, Corner3 ... for the next corners.").Opt(),
                        Str("SegsExpanded", "Segments expanded", "Editor state; leave as is."),
                        Dir("L: numbering follows the points in order; R: reverse."),
                        Side("Unused.") });
    LocPoly(t.attributes);
    return t;
}

ModelTypeMeta MakeSingleLine() {
    ModelTypeMeta t{ "Single Line", "twoPoint",
                     "A two-point location: start is where the first light is (with Dir L) and end where the line finishes; the lights lie along the segment between them. center is its midpoint.",
                     { "NumStrings strings of NodesPerString nodes laid out along the line (several strings sit side by side). The buffer is a single row, so there is no Single Line style." }, {} };
    Add(t.attributes, { Int("NumStrings", "# Strings", "Typically the number of controller connections.").Range(1, 100),
                        Int("NodesPerString", "Nodes/String", "Nodes in each string.").Range(1, 10000),
                        Int("LightsPerNode", "Lights/Node", "Physical lights per node.").Range(1, 300),
                        Dir("L: numbering starts at the start (green) end; R: at the end (blue) end."),
                        Side("Unused by single lines.") });
    LocTwoPoint(t.attributes);
    return t;
}

ModelTypeMeta MakeSphere() {
    ModelTypeMeta t{ "Sphere", "boxed", kBoxNote,
                     { "NumStrings strings (meridians) of NodesPerString nodes each; Degrees is how much of the sphere is covered (360 is all the way round)." }, {} };
    Add(t.attributes, { Int("NumStrings", "# Strings", "Typically the number of controller connections.").Range(1, 640),
                        Int("NodesPerString", "Nodes/String", "Nodes in each string.").Range(1, 10000),
                        Int("StrandsPerString", "Strands/String", "How many times each string folds.").Range(1, 2500),
                        Int("Degrees", "Degrees", "Extent round the sphere, 45..360.").Range(45, 360).Unit("degrees"),
                        Int("StartLatitude", "Southern Latitude", "Southern limit, -89 to -1 degrees.").Range(-89, -1).Unit("degrees"),
                        Int("EndLatitude", "Northern Latitude", "Northern limit, 1 to 89 degrees.").Range(1, 89).Unit("degrees"),
                        Bool("NoZig", "Don't Zig Zag", "Every string runs the same way."),
                        Bool("AlternateNodes", "Alternate Nodes", "Alternate nodes."),
                        Int("LowDefinition", "Low Definition Factor", "100 is full detail; lower thins the lights drawn in the layout.").Range(1, 100).Unit("percent").Opt(),
                        Dir("L: starts at the left; R: at the right."),
                        Side("T: starts at the top; B: at the bottom.") });
    LocBoxed(t.attributes);
    return t;
}

ModelTypeMeta MakeSpinner() {
    ModelTypeMeta t{ "Spinner", "boxed", kBoxNote,
                     { "NumStrings strings, each ArmsPerString arms of NodesPerArm nodes, radiating from the centre. The editor's Starting Location is Dir + StartSide + Alternate "
                       "(Center CCW: L,T; Center CW: R,T; End CCW: L,B; End CW: R,B; Center Alternate CCW/CW: Alternate with L/R)." },
                     {} };
    Add(t.attributes, { Int("NumStrings", "# Strings", "Typically the number of controller connections.").Range(1, 640),
                        Int("ArmsPerString", "Arms/String", "Arms in each string.").Range(1, 250),
                        Int("NodesPerArm", "Lights/Arm", "Nodes on each arm.").Range(0, 200),
                        Int("Hollow", "Hollow %", "Empty middle as a percentage of the radius, 0..80.").Range(0, 80).Unit("percent"),
                        Int("StartAngle", "Start Angle", "Angle of the first arm, -360..360 degrees.").Range(-360, 360).Unit("degrees"),
                        Int("Arc", "Arc", "How much of a circle the arms cover, 1..360 degrees.").Range(1, 360).Unit("degrees"),
                        Bool("Alternate", "Alternate", "Alternate arms are numbered from the other end (Center Alternate start)."),
                        Bool("ZigZag", "Zig-Zag Start", "Arms zig-zag."),
                        Dir("L: counter-clockwise; R: clockwise."),
                        Side("T: numbering starts at the centre; B: at the arm ends.") });
    LocBoxed(t.attributes);
    return t;
}

ModelTypeMeta MakeStar() {
    ModelTypeMeta t{ "Star", "boxed", kBoxNote,
                     { "NumStrings strings of NodesPerString nodes form a star of StarPoints points; LayerSizes makes concentric layers. The extra buffer style 'Layer Star' gives one row per layer." }, {} };
    Add(t.attributes, { Int("NumStrings", "# Strings", "Typically the number of controller connections.").Range(1, 640),
                        Int("NodesPerString", "Nodes/String", "Nodes in each string.").Range(1, 10000),
                        Int("StarPoints", "# Points", "Points of the star.").Range(1, 250),
                        Str("LayerSizes", "Layer sizes", "Comma-separated node counts, one per concentric layer."),
                        Flt("starRatio", "Outer to Inner Ratio", "Ratio of the outer radius to the inner radius (default 2.618 for a pentagram)."),
                        Int("starCenterPercent", "Inner Layer %", "Inner layer size as a percentage (0..100); -1 when unset.").Range(-1, 100).Unit("percent"),
                        Enum("StarStartLocation", "Starting Location", "Where numbering starts.",
                             { { "Top Ctr-CCW", "Top Ctr-CCW" }, { "Top Ctr-CW", "Top Ctr-CW" }, { "Top Ctr-CCW Inside", "Top Ctr-CCW Inside" }, { "Top Ctr-CW Inside", "Top Ctr-CW Inside" },
                               { "Bottom Ctr-CW", "Bottom Ctr-CW" }, { "Bottom Ctr-CCW", "Bottom Ctr-CCW" }, { "Bottom Ctr-CW Inside", "Bottom Ctr-CW Inside" }, { "Bottom Ctr-CCW Inside", "Bottom Ctr-CCW Inside" },
                               { "Left Bottom-CW", "Left Bottom-CW" }, { "Left Bottom-CCW", "Left Bottom-CCW" }, { "Right Bottom-CW", "Right Bottom-CW" }, { "Right Bottom-CCW", "Right Bottom-CCW" } }),
                        Dir("Stored with the model; StarStartLocation decides the start."),
                        Side("Stored with the model; StarStartLocation decides the start.") });
    LocBoxed(t.attributes);
    return t;
}

ModelTypeMeta MakeTree() {
    ModelTypeMeta t{ "Tree", "boxed",
                     "A boxed location: center is the middle of the model's box. The tree stands in the box with its base at the bottom edge and its top at the top edge "
                     "(round trees are a cone that narrows by TreeBottomTopRatio, 0 for a cylinder), so the box height is the tree's height and the width is its base width. "
                     "size is the box in world units; getModelInfo bounds gives the extent the lights cover.",
                     { "NumStrings strings of NodesPerString nodes. Round: strings run from base to top round the cone, spread over TreeDegrees (360 is all the way round). Flat: a flat triangle. Ribbon: a flat ribbon.",
                       "StrandDir says whether each string runs up the tree (Vertical) or round it (Horizontal). TreeType 0 round, 1 flat, 2 ribbon." },
                     {} };
    Add(t.attributes, { Int("NumStrings", "# Strings", "Strings (typically one per controller connection); each is a strand of the tree.").Range(1, 640),
                        Int("NodesPerString", "Nodes/String", "Nodes in each string.").Range(1, 10000),
                        Int("StrandsPerString", "Strands/String", "How many times each string folds.").Range(1, 2500),
                        Enum("TreeType", "Type", "Round (cone), flat or ribbon.", { { "0", "Round" }, { "1", "Flat" }, { "2", "Ribbon" } }),
                        Flt("TreeDegrees", "Degrees", "Round trees: how much of a circle the strings cover, 1..360.").Range(1, 360).Unit("degrees"),
                        Flt("TreeRotation", "Rotation", "Round trees: rotation of the first string, -360..360 degrees.").Range(-360, 360).Unit("degrees"),
                        Flt("TreeSpiralRotations", "Spiral Wraps", "Round trees: how many times the strings spiral round, -200..200 (0 is straight up).").Range(-200, 200),
                        Flt("TreeBottomTopRatio", "Bottom/Top Ratio", "Base radius divided by top radius, -50..50 (6: the top is a sixth of the base; 0: no taper, a cylinder; negative: inverted, the top wider than the base).").Range(-50, 50),
                        Flt("TreePerspective", "Perspective", "Stored as a fraction: the editor shows it x10 (0..10). 0.2 is the default.").Range(0, 1),
                        Enum("StrandDir", "Strand Direction", "Whether strings run up the tree or round it.", { { "Horizontal", "Horizontal" }, { "Vertical", "Vertical" } }),
                        Bool("NoZig", "Don't Zig Zag", "Every strand runs the same way."),
                        Bool("AlternateNodes", "Alternate Nodes", "Alternate nodes."),
                        Int("exportFirstStrand", "Export first strand", "Editor setting for exports; leave as is.").Opt(),
                        Dir("StrandDir Vertical: strands are columns of the buffer; L puts the first strand at the left and later ones to the right, R the reverse. StrandDir Horizontal: strands are rows; L makes the first strand run left to right, R right to left. Unless NoZig, alternate strands run the opposite way."),
                        Side("StrandDir Vertical: B makes each strand's first node the bottom of the buffer (the base of the tree), T the top. StrandDir Horizontal: B puts the first strand in the bottom row, T in the top row.") });
    LocBoxed(t.attributes);
    return t;
}

ModelTypeMeta MakeWindowFrame() {
    ModelTypeMeta t{ "Window Frame", "boxed", kBoxNote,
                     { "A rectangle of lights: TopNodes across the top, BottomNodes across the bottom and SideNodes up each side." }, {} };
    Add(t.attributes, { Int("TopNodes", "# Lights Top", "Lights along the top.").Range(0, 1000),
                        Int("SideNodes", "# Lights Left/Right", "Lights up each side.").Range(0, 1000),
                        Int("BottomNodes", "# Lights Bottom", "Lights along the bottom.").Range(0, 1000),
                        Enum("Rotation", "Direction", "Which way numbering runs round the frame.", { { "Clockwise", "Clockwise" }, { "Counter Clockwise", "Counter Clockwise" } }),
                        Dir("L: starts on the left; R: on the right."),
                        Side("T: starts at the top; B: at the bottom. With Dir these are the Starting Location: Top Left = L+T, Top Right = R+T, Bottom Left = L+B, Bottom Right = R+B.") });
    LocBoxed(t.attributes);
    return t;
}

ModelTypeMeta MakeWreath() {
    ModelTypeMeta t{ "Wreath", "boxed", kBoxNote, { "NumStrings strings of NodesPerString nodes round a ring." }, {} };
    Add(t.attributes, { Int("NumStrings", "# Strings", "Typically the number of controller connections.").Range(1, 640),
                        Int("NodesPerString", "Nodes/String", "Nodes in each string.").Range(1, 640),
                        Dir("L: starts counter-clockwise (Top/Bottom Ctr-CCW); R: clockwise."),
                        Side("T: starts at the top; B: at the bottom.") });
    LocBoxed(t.attributes);
    return t;
}

// ---- DMX ----------------------------------------------------------------------

const char* const kDmxBoxNote =
    "A boxed location: center is the middle of the model's box; size is the box in world units. ";

void DmxCommon(List& l) {
    Add(l, { Dir("Unused by DMX models."), Side("Unused by DMX models."),
             Int("DmxPresetChannel0", "Fixed Channel 1 DMX Channel", "A channel (1-based within the model) held at a fixed value whenever pixel effects drive the model, e.g. a mode or lamp-on channel. Up to 25, without gaps: DmxPresetChannel1 / DmxPresetValue1 / DmxPresetDesc1 are the second...").Range(1, 512).Opt(),
             Int("DmxPresetValue0", "Fixed Channel 1 DMX Value", "The value DmxPresetChannel0 is held at. Both are needed; 0 leaves the channel alone, except on a light bar, which holds it at 0.").Range(0, 255).Opt(),
             Str("DmxPresetDesc0", "Fixed Channel 1 Description", "What the fixed channel is for.").Opt() });
}

// Only the moving heads read their colour type back (chooseType); the others
// are always RGBW. A record only holds its own colour type's attributes and a
// default model is RGBW, so the other types' are optional.
void DmxColor(List& l, bool chooseType) {
    if (chooseType) {
        Add(l, { Enum("DmxColorType", "Color Type", "How colour is driven: RGBW channels (DmxRedChannel...), a colour wheel (DmxColorWheel...), CMYW channels (DmxCyanChannel...) or none. Set the attributes of the type chosen in the same call.",
                      { { "0", "RGBW" }, { "1", "Color Wheel" }, { "2", "CMYW" }, { "3", "Unused" } }) });
    } else {
        Add(l, { Enum("DmxColorType", "Color Type", "Always RGBW for this type. Only the moving heads can have a colour wheel or CMYW.", { { "0", "RGBW" } }) });
    }
    Add(l, { Int("DmxRedChannel", "Red Channel", "RGBW: DMX channel (1-based within the model) that carries red; 0 for none.").Range(0, 512),
             Int("DmxGreenChannel", "Green Channel", "RGBW: channel for green; 0 for none.").Range(0, 512),
             Int("DmxBlueChannel", "Blue Channel", "RGBW: channel for blue; 0 for none.").Range(0, 512),
             Int("DmxWhiteChannel", "White Channel", "RGBW and CMYW: channel for white; 0 for none.").Range(0, 512) });
    for (const char* c : { "Red", "Green", "Blue", "White" }) {
        const std::string n = c;
        Add(l, { Int(("Dmx" + n + "Brightness").c_str(), ("PWM " + n + " Brightness").c_str(), ("RGBW on a controller's PWM ports: brightness of " + n + " in percent (100 when absent).").c_str()).Range(0, 200).Unit("%").Opt(),
                 Flt(("Dmx" + n + "Gamma").c_str(), ("PWM " + n + " Gamma").c_str(), ("RGBW on a controller's PWM ports: gamma of " + n + " (1 when absent).").c_str()).Range(0.1, 5).Opt() });
    }
    if (!chooseType) return;
    Add(l, { Int("DmxCyanChannel", "Cyan Channel", "CMYW: channel for cyan; 0 for none.").Range(0, 512).Opt(),
             Int("DmxMagentaChannel", "Magenta Channel", "CMYW: channel for magenta; 0 for none.").Range(0, 512).Opt(),
             Int("DmxYellowChannel", "Yellow Channel", "CMYW: channel for yellow; 0 for none.").Range(0, 512).Opt(),
             Int("DmxColorWheelChannel", "Color Wheel Channel", "Color wheel: the channel (1-based) that turns the wheel; 0 for none.").Range(0, 512).Opt(),
             Int("DmxDimmerChannel", "Color Wheel Dimmer Channel", "Color wheel: a dimmer channel set from the colour's brightness when a colour is picked; 0 when the dimmer is driven directly.").Range(0, 512).Opt(),
             Int("DmxColorWheelDelay", "Color Wheel Delay", "Color wheel: how long the wheel takes to change colour; the beam is dark meanwhile.").Range(0, 10000).Unit("ms").Opt(),
             Col("DmxColorWheelColor0", "Color Wheel Color 1", "Color wheel: the first colour on the wheel (#rrggbb). Up to 25, without gaps: DmxColorWheelColor1 / DmxColorWheelDMX1 are the second...").Opt(),
             Int("DmxColorWheelDMX0", "Color Wheel Color 1 DMX", "Color wheel: the wheel channel's value that shows DmxColorWheelColor0. Both are needed.").Range(0, 255).Opt(),
             Bool("DmxColorWheelSplit", "Split Colors", "Color wheel: the wheel moves smoothly with its channel, so values between two colours show both in the beam.").Opt(),
             Int("DmxColorWheelScroll0Min", "Scroll 1 DMX Min", "Color wheel: bottom of a slice of the wheel channel that spins the wheel. Up to 8, without gaps: DmxColorWheelScroll1Min... are the second.").Range(0, 255).Opt(),
             Int("DmxColorWheelScroll0Max", "Scroll 1 DMX Max", "Top of that slice.").Range(0, 255).Opt(),
             Flt("DmxColorWheelScroll0From", "Scroll 1 Speed at Min", "Wheel turns per minute at the bottom of the slice; negative turns it backwards.").Range(-300, 300).Unit("rpm").Opt(),
             Flt("DmxColorWheelScroll0To", "Scroll 1 Speed at Max", "Wheel turns per minute at the top of the slice.").Range(-300, 300).Unit("rpm").Opt() });
}

void DmxShutter(List& l) {
    Add(l, { Int("DmxShutterChannel", "Shutter Channel", "DMX channel (1-based) of the shutter; 0 for none.").Range(0, 512),
             Int("DmxShutterOpen", "Shutter Open Threshold", "Shutter channel values at or above this show the beam open.").Range(-255, 255),
             Int("DmxShutterOnValue", "Shutter On Value", "Value written to the shutter channel to open it (0 for 'none').").Range(0, 255) });
}

void DmxBeam(List& l, bool orient) {
    Add(l, { Flt("DmxBeamLength", "Beam Display Length", "Length the beam is drawn at in the layout. Display only.").Range(0, 100),
             Flt("DmxBeamWidth", "Beam Display Width", "Width the beam is drawn at in the layout. Display only.").Range(0.01, 150) });
    if (orient) Add(l, { Int("DmxBeamOrient", "Beam Orientation", "Orientation of the drawn beam, 0..360 degrees.").Range(0, 360).Unit("degrees"),
                         Flt("DmxBeamYOffset", "Beam Y Offset", "Offset of the beam in y when drawn.").Range(0, 500) });
}

void DmxOptics(List& l) {
    struct Feature {
        const char* name;
        const char* fromHelp;
        const char* toHelp;
    };
    const Feature features[] = {
        { "Zoom", "Beam angle in degrees at DMX Min.", "Beam angle in degrees at DMX Max." },
        { "Iris", "How far open the iris is, in percent, at DMX Min.", "How far open the iris is, in percent, at DMX Max." },
        { "Focus", nullptr, nullptr },
        { "Frost", "Amount of frost, in percent, at DMX Min.", "Amount of frost, in percent, at DMX Max." },
    };
    for (const auto& f : features) {
        std::string n = f.name;
        Add(l, { Int(("Dmx" + n + "Channel").c_str(), (n + " Channel").c_str(), ("Channel (1-based) of the " + n + "; 0 for none.").c_str()).Range(0, 512).Opt(),
                 Int(("Dmx" + n + "FineChannel").c_str(), (n + " Fine Channel").c_str(), ("Fine channel of a 16 bit " + n + "; 0 for none.").c_str()).Range(0, 512).Opt(),
                 Int(("Dmx" + n + "DmxMin").c_str(), (n + " DMX Min").c_str(), ("Bottom of the " + n + " channel's useful travel.").c_str()).Range(0, 255).Opt(),
                 Int(("Dmx" + n + "DmxMax").c_str(), (n + " DMX Max").c_str(), ("Top of the " + n + " channel's useful travel.").c_str()).Range(0, 255).Opt() });
        if (f.fromHelp != nullptr) {
            Add(l, { Flt(("Dmx" + n + "From").c_str(), (n + " at DMX Min").c_str(), f.fromHelp).Range(0, 170).Opt(),
                     Flt(("Dmx" + n + "To").c_str(), (n + " at DMX Max").c_str(), f.toHelp).Range(0, 170).Opt() });
        }
    }
    Add(l, { Flt("DmxFocusSharp", "Focus Sharp Point", "Percent of the focus travel where the beam is sharp; the preview softens it either side.").Range(0, 100).Opt() });
}

void DmxGobo(List& l) {
    for (int w = 1; w <= 2; ++w) {
        std::string p = "DmxGobo" + std::to_string(w);
        std::string n = "Gobo Wheel " + std::to_string(w);
        Add(l, { Int((p + "Channel").c_str(), (n + " Channel").c_str(), ("Channel (1-based) that selects the gobo on wheel " + std::to_string(w) + "; 0 for none.").c_str()).Range(0, 512).Opt(),
                 Int((p + "RotationChannel").c_str(), (n + " Rotation Channel").c_str(), "Channel that indexes or spins the gobo; 0 for none.").Range(0, 512).Opt(),
                 Int((p + "RotationFineChannel").c_str(), (n + " Rotation Fine Channel").c_str(), "Fine channel of a 16 bit rotation; 0 for none.").Range(0, 512).Opt() });
    }
}

void DmxPrism(List& l) {
    Add(l, { Int("DmxPrismChannel", "Prism Channel", "Channel (1-based) that puts a prism in the beam; 0 for none.").Range(0, 512).Opt(),
             Int("DmxPrismRotationChannel", "Prism Rotation Channel", "Channel that indexes or spins the prism; 0 for none.").Range(0, 512).Opt(),
             Int("DmxPrismRotationFineChannel", "Prism Rotation Fine Channel", "Fine channel of a 16 bit prism rotation; 0 for none.").Range(0, 512).Opt() });
}

void EmitterAttrs(List& l, const char* head, bool hasHeight) {
    Add(l, { Int("EmitterHeads", (std::string("# ") + head + "s").c_str(), "How many identical heads (1..128). Each repeats the same block of channels.").Range(1, 128),
             Enum("EmitterArrangement", "Arrangement", "Heads in a line across the box, or round a ring.", { { "0", "Line" }, { "1", "Ring" } }),
             Enum("EmitterChannelLayout", "Channel Layout", "Per head: each head's channels together (Head 1 Height, Head 1 Arm, Head 2 Height...). Grouped: every head's first function, then every head's second, and so on.",
                  { { "0", "Per head" }, { "1", "Grouped by Function" } }),
             Bool("EmitterPanChannel", "Pan Channel", "Adds a channel per head that turns it about the vertical; 128 is the fixed aim. Adds channels after the head's other ones."),
             Bool("EmitterTiltChannel", "Tilt Channel", "Adds a channel per head that leans it away from its fixed tilt; 128 is the fixed aim."),
             Flt("EmitterMaxHeight", "Max Height", "How far the output reaches at full strength, in real metres. The model's box height in the layout stands for this distance, so it also gives the box's real scale.").Range(0.1, 200).Unit("m"),
             Flt("EmitterSprayAngle", "Spray Angle", "Full width of the spray cone in degrees.").Range(0, 90).Unit("degrees"),
             Flt("EmitterFixedTilt", "Fixed Tilt", "Degrees each head leans from vertical (positive leans toward Fixed Pan's direction). Leaning output flies lower and further.").Range(-85, 85).Unit("degrees"),
             Flt("EmitterFixedPan", "Fixed Pan", "Direction of the lean in degrees: 0 is to the right, 90 toward the front.").Range(-360, 360).Unit("degrees"),
             Enum("EmitterAimPattern", "Aim Pattern", "How each head's fixed pan is chosen: Same for all, Outward/Inward (away from or toward the middle of the line or ring), Alternate (every other one turned around).",
                  { { "0", "Same" }, { "1", "Outward" }, { "2", "Inward" }, { "3", "Alternate" } }),
             Flt("EmitterPanRange", "Pan Range", "Degrees the pan channel covers from 0 to 255, centred on the fixed aim (only with a pan channel).").Range(0, 720).Unit("degrees"),
             Flt("EmitterTiltRange", "Tilt Range", "Degrees the tilt channel covers from 0 to 255, centred on the fixed tilt (only with a tilt channel).").Range(0, 170).Unit("degrees"),
             Int("EmitterMotionResponse", "Motion Response", "Time for a head to move across its whole pan or tilt range.").Range(0, 30000).Unit("ms"),
             Int("EmitterResponse", "Response", "Time from off to full output; drives the preview's look and Check Sequence.").Range(0, 30000).Unit("ms"),
             Int("DmxChannelCount", "# Channels", "Total channels: heads x channels per head. Worked out from the settings; don't set it.").Range(1, 512) });
    if (hasHeight) {
        Add(l, { Bool("EmitterHeight16Bit", "16 Bit Height", "The height channel is a coarse + fine pair (two channels). Applies to the model's height/output channel only."),
                 Flt("EmitterHeightGamma", "Height Curve", "Height = (value / max) ^ curve; 1 is linear, a pump on a drive is nearer 2.").Range(0.1, 5),
                 Int("EmitterHeightStart", "Start Value", "The DMX value (0..254, as 8 bit) where output first appears; below it the unit only ticks over. Pixel effects write from here up.").Range(0, 254),
                 Int("EmitterHeightMax", "Max Value", "The DMX value (1..255, as 8 bit) that gives Max Height. 16 bit channels scale both.").Range(1, 255) });
    } else {
        Add(l, { Bool("EmitterHeight16Bit", "16 Bit Height", "Not used by this model (it has no height channel).").Opt(),
                 Flt("EmitterHeightGamma", "Height Curve", "Not used by this model.").Opt(),
                 Int("EmitterHeightStart", "Start Value", "Not used by this model.").Opt(),
                 Int("EmitterHeightMax", "Max Value", "Not used by this model.").Opt() });
    }
}

const char* const kEmitterLocation =
    "A boxed location: center is the middle of the model's box. The box is a drawing aid: its bottom edge is the base the heads stand on and its height stands for EmitterMaxHeight real metres "
    "(world units per metre = size.height / EmitterMaxHeight). The heads sit in a line across the box's width (a ring when EmitterArrangement is 1, about 0.9 of the box across), "
    "each nozzle 3% of the box height above the bottom edge, so the nozzle height is center.y - size.height/2 + 0.03 x size.height (before rotation). The output rises from the nozzle. "
    "getModelInfo gives every head's world position and aim for emitters.";

const char* const kEmitterBuffer =
    "The Per Head buffer style is one pixel per head: its brightness is the height (through the Start/Max calibration), its colour the lights, and any lit pixel opens the valve or arms the machine. "
    "The other styles are the raw channels (the DMX effect writes raw values).";

ModelTypeMeta MakeColdSpark() {
    ModelTypeMeta t{ "DmxColdSpark", "boxed", kEmitterLocation,
                     { "A row or ring of cold spark machines. Each head has a Height (output) channel (8 bit, or Height + Height Fine when 16 bit), and, with ColdSparkArm, an Arm channel (heat/safety) that must hold a value inside the arm window before the machine fires. Pan and Tilt channels are optional extras after those.",
                       "Channel names are \"Head N Height\", \"Head N Height Fine\", \"Head N Arm\" (just \"Height\" and \"Arm\" with one head); getModelInfo lists them with their absolute channel numbers.",
                       "Arm window: ColdSparkArmMin..ColdSparkArmMax is the range of arm values that enables the machine (makers differ: 240-255, 50-200, 50-100...; some treat a value above the window, often 255, as an emergency stop). A lit head writes ColdSparkArmOn, kept inside the window.",
                       "Warm-up: most machines need minutes after the arm channel comes on before they fire. ColdSparkWarmUp (seconds, default 300) is how long; Check Sequence warns when the output fires sooner than that after the arm came on (arm the machine earlier, or from the start of the sequence), and when the output is on while the arm channel is outside its window. 0 turns the warm-up check off. A machine armed from the first frame is assumed to be warmed up already.",
                       "Height calibration: EmitterHeightStart is the DMX value where sparks first appear and EmitterHeightMax the value that gives EmitterMaxHeight; pixel effects (Per Head style) scale between them.",
                       kEmitterBuffer },
                     {} };
    EmitterAttrs(t.attributes, "Head", true);
    Add(t.attributes, { Bool("ColdSparkArm", "Arm Channel", "A channel per head that must hold a value inside the arm window before the machine fires. Adds a channel after Height."),
                        Int("ColdSparkArmMin", "Arm Window Min", "Lowest arm value that heats/enables the machine.").Range(0, 255),
                        Int("ColdSparkArmMax", "Arm Window Max", "Highest arm value that enables the machine.").Range(0, 255),
                        Int("ColdSparkArmOn", "Arm On Value", "The value a lit head writes to the arm channel; kept inside the window.").Range(0, 255),
                        Int("ColdSparkBurnTime", "Spark Burn Time", "How long the longest-lived sparks glow before burning out (preview look).").Range(100, 10000).Unit("ms"),
                        Int("ColdSparkWarmUp", "Warm-Up Time", "How long the machine needs after its arm channel comes on before it fires. Check Sequence warns about firing sooner; 0 turns the check off.").Range(0, 1800).Unit("s") });
    DmxCommon(t.attributes);
    LocBoxed(t.attributes);
    return t;
}

ModelTypeMeta MakeCO2() {
    ModelTypeMeta t{ "DmxCO2", "boxed", kEmitterLocation,
                     { "A row or ring of CO2 jets. Each head has one Valve channel: 128 and above opens it, below closes it (an on/off channel, no height or 16 bit option). Optional Pan/Tilt channels follow.",
                       "Channel names \"Head N Valve\" (just \"Valve\" with one head).",
                       "Check Sequence warns when a valve opens again sooner than CO2MinValveCycle after it last opened and about a single blast longer than CO2MaxBlast; 0 turns either check off.",
                       "EmitterMaxHeight is how far the blast reaches in metres.", kEmitterBuffer },
                     {} };
    EmitterAttrs(t.attributes, "Jet", false);
    Add(t.attributes, { Int("CO2MinValveCycle", "Min Valve Cycle", "Check Sequence warns when a valve opens again sooner than this after it last opened. 0 turns the check off.").Range(0, 10000).Unit("ms"),
                        Flt("CO2MaxBlast", "Max Blast", "Check Sequence warns about a single blast longer than this. 0 turns the check off.").Range(0, 600).Unit("s") });
    DmxCommon(t.attributes);
    LocBoxed(t.attributes);
    return t;
}

ModelTypeMeta MakeFlame() {
    ModelTypeMeta t{ "DmxFlame", "boxed", kEmitterLocation,
                     { "A row or ring of flame units (projectors or poofers). Each head has a Fire channel and, with FlameSafety, a Safety channel that must hold a value inside the safety window before the unit fires. Optional Pan/Tilt channels follow.",
                       "FlameFireMode 0 (On/Off): Fire is an on/off channel, 128 and above fires a full-height flame (no height or 16 bit option). 1 (Variable Height): the value sets the flame height (8 or 16 bit, with the Start/Max calibration).",
                       "Safety window: FlameSafetyMin..FlameSafetyMax arms the unit (makers differ: 102-153, 153-204, 50-200, 128-255...; a value above the window, often 255, is usually an emergency stop). A lit head writes FlameSafetyOn, kept inside the window. This is fire equipment: set the window from the unit's manual.",
                       "Check Sequence warns about a burn longer than FlameMaxBurn, a head burning more than FlameMaxDuty percent of any minute, and (FlameRequireSafety) a flame model with no safety channel that fires. 0 turns each limit off (duty 0 or 100).",
                       "Channel names \"Head N Fire\" (\"Head N Fire Fine\"), \"Head N Safety\".", kEmitterBuffer },
                     {} };
    EmitterAttrs(t.attributes, "Head", true);
    Add(t.attributes, { Enum("FlameFireMode", "Fire Mode", "On/Off: 128 and above fires a full-height flame. Variable Height: the value sets the flame height.", { { "0", "On/Off" }, { "1", "Variable Height" } }),
                        Enum("FlameStyle", "Flame Style", "Projector: a column of flame that dies away when the fire stops. Poofer: each burst rolls off as a fireball that floats up and burns out.", { { "0", "Projector" }, { "1", "Poofer" } }),
                        Bool("FlameSafety", "Safety Channel", "A channel per head that must hold a value inside the safety window before the unit fires."),
                        Int("FlameSafetyMin", "Safety Window Min", "Lowest safety value that arms the unit.").Range(0, 255),
                        Int("FlameSafetyMax", "Safety Window Max", "Highest safety value that arms the unit.").Range(0, 255),
                        Int("FlameSafetyOn", "Safety On Value", "The value a lit head writes to the safety channel; kept inside the window.").Range(0, 255),
                        Flt("FlameBurnOff", "Burn-Off Time", "Poofer: how long a released fireball burns as it rises.").Range(0.2, 5).Unit("s"),
                        Flt("FlameRise", "Rise Speed", "Poofer: how fast a fireball starts floating up; it slows as it cools.").Range(0, 10).Unit("m/s"),
                        Flt("FlameMaxBurn", "Max Burn", "Check Sequence warns about a single burn longer than this. 0 turns the check off.").Range(0, 600).Unit("s"),
                        Int("FlameMaxDuty", "Max Duty", "Check Sequence warns when a head burns more than this share of any minute. 0 or 100 turns the check off.").Range(0, 100).Unit("percent"),
                        Bool("FlameRequireSafety", "Require Safety", "Check Sequence warns when a flame model with no safety channel fires. Turn off for a unit that has none.") });
    DmxCommon(t.attributes);
    LocBoxed(t.attributes);
    return t;
}

ModelTypeMeta MakeFountain() {
    ModelTypeMeta t{ "DmxFountain", "boxed", kEmitterLocation,
                     { "A row or ring of water nozzles. Each nozzle has a Height channel (pump/output; 8 bit, or Height + Height Fine), an optional Valve channel (on/off: 128 and above opens), optional Pan/Tilt, and optional lights (RGB or RGBW channels) after those.",
                       "Channel names \"Nozzle N Height\", \"Nozzle N Valve\", \"Nozzle N Red\"... (\"Height\"... with one nozzle).",
                       "Check Sequence warns when a pump is started again sooner than FountainMinPumpRestart seconds after it stopped (pump makers ask for about 10 s off between starts) and when a valve opens again sooner than FountainMinValveCycle ms after it last opened (fast fountain valves manage about 100 ms, irrigation valves need 1000-2000 ms). 0 turns each check off.",
                       "EmitterResponse is the pump response (time from off to full height); EmitterMaxHeight the height at full output; EmitterHeightStart/Max calibrate pumps that differ.", kEmitterBuffer },
                     {} };
    EmitterAttrs(t.attributes, "Nozzle", true);
    Add(t.attributes, { Bool("FountainValve", "Valve Channel", "An on/off channel per nozzle. 128 and above opens the valve."),
                        Enum("FountainColor", "Lights", "Colour channels per nozzle.", { { "0", "None" }, { "1", "RGB" }, { "2", "RGBW" } }),
                        Enum("FountainStream", "Stream", "Spray: a jet of separate drops. Laminar: one smooth unbroken rod of water, like leaping-jet nozzles.", { { "0", "Spray" }, { "1", "Laminar" } }),
                        Bool("FountainSplash", "Splash", "Water landing back at the nozzles' height splashes up and spreads in rings of foam. Turn off when the water lands somewhere else."),
                        Int("FountainMinPumpRestart", "Min Pump Restart", "Check Sequence warns when a pump restarts sooner than this after it stopped. 0 turns the check off.").Range(0, 600).Unit("s"),
                        Int("FountainMinValveCycle", "Min Valve Cycle", "Check Sequence warns when a valve opens again sooner than this after it last opened. 0 turns the check off.").Range(0, 10000).Unit("ms") });
    DmxCommon(t.attributes);
    LocBoxed(t.attributes);
    return t;
}

ModelTypeMeta MakeSmoke() {
    ModelTypeMeta t{ "DmxSmoke", "boxed", kEmitterLocation,
                     { "A smoke or fog machine (EmitterHeads machines). Each head has one Output channel (8 bit, or Output + Output Fine). The smoke is blown from the nozzle along its aim; the default aim is fixed 80 degrees tilt (nearly horizontal). EmitterMaxHeight is the throw in metres.",
                       "Check Sequence warns when a machine runs longer than SmokeMaxRun seconds without a break; 0 turns it off.",
                       "Channel names \"Head N Output\".", kEmitterBuffer },
                     {} };
    EmitterAttrs(t.attributes, "Head", true);
    Add(t.attributes, { Enum("SmokeStyle", "Smoke Style", "Fog: drifts and slowly rises. Low Fog: chilled smoke that sinks and spreads along the ground.", { { "0", "Fog" }, { "1", "Low Fog" } }),
                        Flt("SmokeMaxRun", "Max Run", "Check Sequence warns when a machine runs longer than this without a break. 0 turns the check off.").Range(0, 3600).Unit("s") });
    DmxCommon(t.attributes);
    LocBoxed(t.attributes);
    return t;
}

void FanAttrs(List& l, bool fanByDefault) {
    Add(l, { Bool("EmitterFan", "Fan Channel", fanByDefault ? "A fan speed channel per head, after Output (on by default)." : "A fan speed channel per head, after Output (off by default: the fan runs with the output on one channel)."),
             Enum("EmitterFanMode", "Fan Mode", "How pixel effects (Per Head and groups) drive the fan. Held: at Fan Level in every frame of every sequence. Follows Output: at Fan Level while the head's output is on. DMX Effect Only: only the DMX effect sets it.",
                  { { "0", "Held On All Sequence" }, { "1", "Follows Output" }, { "2", "DMX Effect Only" } }),
             Int("EmitterFanLevel", "Fan Level", "The fan value pixel effects write (Held, Follows Output).").Range(0, 255),
             Int("EmitterFanMin", "Min Fan", "Check Sequence warns when the output runs with the fan below this.").Range(0, 255),
             Flt("EmitterDropHeight", "Drop Height", "How far below the machine the ground is; what it throws falls this far before it lands.").Range(0, 100).Unit("m") });
}

ModelTypeMeta MakeSnow() {
    ModelTypeMeta t{ "DmxSnow", "boxed", kEmitterLocation,
                     { "A snow machine (EmitterHeads machines). Each head has an Output channel (the fluid pump; 8 bit, or Output + Output Fine) and, by default, a Fan channel. Flakes are blown out along the aim, then drift down, swaying, until they have fallen EmitterDropHeight below the machine. The default aim is 40 degrees tilt. EmitterMaxHeight is the throw in metres at full fan.",
                       "Check Sequence warns when the pump runs with the fan below EmitterFanMin, and when a machine runs longer than SnowMaxRun seconds without a break (0, the default, turns that off).",
                       "Channel names \"Machine N Output\", \"Machine N Fan\".", kEmitterBuffer },
                     {} };
    EmitterAttrs(t.attributes, "Machine", true);
    FanAttrs(t.attributes, true);
    Add(t.attributes, { Flt("SnowMaxRun", "Max Run", "Check Sequence warns when a machine runs longer than this without a break. 0 turns the check off.").Range(0, 3600).Unit("s") });
    DmxCommon(t.attributes);
    LocBoxed(t.attributes);
    return t;
}

ModelTypeMeta MakeBubble() {
    ModelTypeMeta t{ "DmxBubble", "boxed", kEmitterLocation,
                     { "A bubble machine (EmitterHeads machines). Each head has an Output channel (the wand wheel, or wheel and fan together), an optional Fan channel, an optional Haze channel (bubble-haze machines fill the bubbles with fog, which lingers briefly when they pop) and optional RGB lights that tint the bubbles. Bubbles are blown out along the aim, sink slowly and wander, then pop after 2 to 10 s or when they have fallen EmitterDropHeight below the machine. The default aim is 55 degrees tilt. EmitterMaxHeight is the throw in metres at full fan.",
                       "Check Sequence warns when the output runs with the fan below EmitterFanMin, when a machine runs longer than BubbleMaxRun seconds without a break (0, the default, turns that off), and when haze is asked for less than BubbleHazeWarmUp seconds into the sequence (0, the default, turns that off).",
                       "Channel names \"Machine N Output\", \"Machine N Fan\", \"Machine N Haze\", \"Machine N Red\"...", kEmitterBuffer },
                     {} };
    EmitterAttrs(t.attributes, "Machine", true);
    FanAttrs(t.attributes, false);
    Add(t.attributes, { Enum("BubbleLights", "Lights", "RGB channels per machine that light the bubbles.", { { "0", "None" }, { "1", "RGB" } }),
                        Flt("BubbleSize", "Bubble Size", "Average bubble diameter.").Range(0.5, 50).Unit("cm"),
                        Flt("BubbleMaxRun", "Max Run", "Check Sequence warns when a machine runs longer than this without a break. 0 turns the check off.").Range(0, 3600).Unit("s"),
                        Bool("BubbleHaze", "Haze Channel", "A haze channel per machine (bubble-haze machines).").Opt(),
                        Bool("BubbleHazePixels", "Haze With Pixel Effects", "In Per Head and groups, a lit pixel turns the haze fully on; otherwise only the DMX effect drives it. Written only with BubbleHaze.").Opt(),
                        Int("BubbleHazeWarmUp", "Haze Warm-Up", "Check Sequence warns when haze is asked for sooner than this into the sequence (the fog heater warming after power-on). 0 turns the check off. Written only with BubbleHaze.").Range(0, 1800).Unit("s").Opt() });
    DmxCommon(t.attributes);
    LocBoxed(t.attributes);
    return t;
}

ModelTypeMeta MakeLightBar() {
    ModelTypeMeta t{ "DmxLightBar", "boxed", std::string(kDmxBoxNote) + "The cells are drawn as lenses in a grid filling the box; in 3D each lit cell throws a short beam toward the front. Tilt turns the whole fixture (T before or after the cells) or each cell (T in the cell) about its long axis, at LightBarTiltTravel in the preview.",
                     { "A fixture made of a grid of identical light cells: LED bars and battens, blinders, segmented strobe bars, small matrix panels, moving bars. LightBarColumns x LightBarRows cells, each with the channels LightBarCellChannels names, one letter per channel: R G B W A (amber) U (UV) D (cell dimmer) S (cell strobe) T (cell tilt) Z (cell zoom) F (fine byte of the D, T or Z before it) - (unused).",
                       "Fixture-wide channels come before the cells (LightBarChannelsBefore) and after them (LightBarChannelsAfter): D master dimmer, S shutter/strobe, T tilt, Z zoom, F the fine byte of the D, T or Z before it, - anything else (set it with a preset, e.g. a mode channel). The shutter ranges (DmxShutter...) say what the S channels do.",
                       "Tilt: DMX 0 to full sweeps LightBarTiltRange degrees centred on straight out of the front (up is positive); a full move takes LightBarTiltTravel ms, and Check Sequence warns when a tilt is asked to move faster. Zoom: the beam angle runs from LightBarZoomAt0 to LightBarZoomAt255 degrees; with no Z the beam width is used. The part \"Tilt\" (fixture-wide tilt) can carry other models.",
                       "The Default buffer style is the cell grid, so pixel effects drive the cells; the master dimmer is held at LightBarDimmerLevel, tilts at LightBarTiltHold, zooms at LightBarZoomHold, the shutter and cell strobes at their open value, cell dimmers at full, and presets at their values. Per Preview, Single Line and As Pixel are cells too. DMX Channels is the raw channel buffer; the DMX effect always renders into it. In a model group each cell is one slot.",
                       "Channel names \"Dimmer\", \"Shutter\", \"Cell N Red\"...; cell 1 is at LightBarStartCorner and the cells run along the rows (alternate rows reversed with LightBarZigZag)." },
                     {} };
    Add(t.attributes, { Int("LightBarColumns", "Columns", "Cells across.").Range(1, 128),
                        Int("LightBarRows", "Rows", "Cells down; at most 512 cells in all.").Range(1, 64),
                        Str("LightBarCellChannels", "Cell Channels", "One letter per channel of a cell, in order: R G B W A U D S T Z F -."),
                        Str("LightBarChannelsBefore", "Channels Before Cells", "One letter per fixture-wide channel before the cells: D S T Z F -."),
                        Str("LightBarChannelsAfter", "Channels After Cells", "One letter per fixture-wide channel after the cells: D S T Z F -."),
                        Enum("LightBarCellLayout", "Cell Layout", "Per Cell: each cell's channels together. Grouped: every cell's first channel, then every cell's second, and so on.",
                             { { "0", "Per Cell" }, { "1", "Grouped" } }),
                        Enum("LightBarStartCorner", "Cell 1", "Where cell 1 is.", { { "0", "Top Left" }, { "1", "Top Right" }, { "2", "Bottom Left" }, { "3", "Bottom Right" } }),
                        Bool("LightBarZigZag", "Zig Zag", "1 when alternate rows run the other way."),
                        Enum("LightBarWhiteMode", "White", "How a pixel colour reaches RGBW cells. Mix: the common part of red, green and blue goes to white and is taken out of them. Add: white gets it and red, green and blue keep it. RGB Only: white stays dark.",
                             { { "0", "Mix" }, { "1", "Add" }, { "2", "RGB Only" } }),
                        Int("LightBarDimmerLevel", "Dimmer Level", "The master dimmer value pixel effects hold.").Range(0, 255),
                        Int("LightBarMaxFlashRate", "Max Flash Rate", "The most flashes a second the SFX effect may ask of the bar, by its strobe or by switching cells on and off; 0 = no limit.").Range(0, 30),
                        Int("LightBarTiltRange", "Tilt Range", "Degrees a tilt sweeps from DMX 0 to full.").Range(0, 720),
                        Int("LightBarTiltTravel", "Tilt Travel Time", "Milliseconds a full tilt move takes; 0 = instant.").Range(0, 60000),
                        Int("LightBarTiltHold", "Tilt Hold", "The tilt value pixel effects hold.").Range(0, 255),
                        Int("LightBarZoomAt0", "Zoom At 0", "Beam angle (degrees) at zoom DMX 0.").Range(1, 120),
                        Int("LightBarZoomAt255", "Zoom At 255", "Beam angle (degrees) at zoom DMX 255.").Range(1, 120),
                        Int("LightBarZoomHold", "Zoom Hold", "The zoom value pixel effects hold.").Range(0, 255) });
    DmxShutter(t.attributes);
    DmxBeam(t.attributes, false);
    DmxCommon(t.attributes);
    LocBoxed(t.attributes);
    return t;
}

ModelTypeMeta MakeFloodlight(const char* type, const char* desc) {
    ModelTypeMeta t{ type, "boxed", std::string(kDmxBoxNote) + "The light is drawn in the box; the beam shows toward the viewer.",
                     { desc,
                       "Channels are numbered from 1 within the model; the colour channel attributes name which channel carries each colour (0 for none). The DMX effect writes raw channel values; pixel-style effects drive the colour channels." },
                     {} };
    Add(t.attributes, { Int("DmxChannelCount", "# Channels", "How many DMX channels the fixture uses (1..512).").Range(1, 512) });
    DmxColor(t.attributes, false);
    DmxShutter(t.attributes);
    DmxBeam(t.attributes, false);
    DmxCommon(t.attributes);
    LocBoxed(t.attributes);
    return t;
}

ModelTypeMeta MakeGeneral() {
    ModelTypeMeta t{ "DmxGeneral", "boxed", std::string(kDmxBoxNote) + "A general fixture is drawn as a box.",
                     { "A plain run of DMX channels with optional RGBW colour mapping. Use it for dimmers, relays and fixtures xLights has no specific model for. The DMX effect writes raw values to its channels; node names label them.",
                       "Channels are numbered from 1 within the model; the colour channel attributes name which channel carries each colour (0 for none)." },
                     {} };
    Add(t.attributes, { Int("DmxChannelCount", "# Channels", "How many DMX channels (1..512).").Range(1, 512) });
    DmxColor(t.attributes, false);
    DmxCommon(t.attributes);
    LocBoxed(t.attributes);
    return t;
}

ModelTypeMeta MakeMovingHead(bool adv) {
    ModelTypeMeta t{ adv ? "DmxMovingHeadAdv" : "DmxMovingHead", "boxed",
                     std::string(kDmxBoxNote) + "The head is drawn at the middle of the box; rotation turns the whole fixture.",
                     { adv ? "A moving head with position zones and a fixture preset. Pan and tilt, dimmer, colour, shutter and the zones are set in the desktop editor; only the attributes below are editable here."
                           : "A moving head. Pan and tilt motors are child elements of the model's record (see getLayoutRecord children) and are not editable as attributes.",
                       "DmxFixture MH1..MH8 chooses which moving head of the show this is for the Moving Head effect (MH1 is the first).",
                       "Channels are numbered from 1 within the model; the dimmer, colour and shutter attributes name which channel does what (0 for none). Check the fixture's manual for its channel order.",
                       "Zoom, Iris, Focus and Frost each take a channel, an optional fine channel and the DMX travel that is linear; Zoom/Iris/Frost also map that travel to an angle or percent. Shutter ranges (closed/open/strobe slices of the shutter channel) are indexed attributes DmxShutterRangeType0, DmxShutterRangeMin0, DmxShutterRangeMax0, DmxShutterRangeFrom0, DmxShutterRangeTo0 (rates in Hz), set in the model editor.",
                       "Gobo wheels 1 and 2 (DmxGobo1..., DmxGobo2...): a channel picks the slot; slots are indexed DmxGobo1Slot0Name/Image/Min/Max (Image is builtin:<Name> or an image file), shake ranges DmxGobo1Shake0Slot/Min/Max/From/To (Hz, Slot 1-based) and rotation ranges DmxGobo1Rotation0Type (Index, Spin, Stop)/Min/Max/From/To (degrees for Index, rpm for Spin, negative = counter-clockwise), set in the model editor.",
                       "Prism (DmxPrism...): a channel picks the slot; slots are indexed DmxPrismSlot0Name/Facets/Linear/Min/Max (Facets 0 = no prism, 2..16 = beams in a ring, or a row when Linear), rotation ranges DmxPrismRotation0Type/Min/Max/From/To like the gobo's. A colour wheel can split colours between slots (DmxColorWheelSplit) and scroll (DmxColorWheelScroll0Min/Max/From/To, wheel turns per minute), set in the model editor." },
                     {} };
    Add(t.attributes, { Int("DmxChannelCount", "# Channels", "How many DMX channels the fixture uses (1..512).").Range(1, 512),
                        Enum("DmxFixture", "Fixture", "Which moving head slot (MH1..MH8) this is for the Moving Head effect.",
                             { { "MH1", "MH1" }, { "MH2", "MH2" }, { "MH3", "MH3" }, { "MH4", "MH4" }, { "MH5", "MH5" }, { "MH6", "MH6" }, { "MH7", "MH7" }, { "MH8", "MH8" } }),
                        Int("MhDimmerChannel", "Dimmer Channel", "Channel of the dimmer (master intensity); 0 for none.").Range(0, 512) });
    if (!adv) {
        Add(t.attributes, { Enum("DmxStyle", "DMX Style", "How the head is drawn in the layout.",
                                 { { "Moving Head Top", "Moving Head Top" }, { "Moving Head Side", "Moving Head Side" }, { "Moving Head Bars", "Moving Head Bars" },
                                   { "Moving Head TopBars", "Moving Head Top Bars" }, { "Moving Head SideBars", "Moving Head Side Bars" }, { "Moving Head 3D", "Moving Head 3D" } }),
                            Bool("HideBody", "Hide Body", "Draw only the beam, not the fixture body.") });
    }
    DmxColor(t.attributes, true);
    DmxShutter(t.attributes);
    DmxBeam(t.attributes, adv);
    DmxOptics(t.attributes);
    DmxGobo(t.attributes);
    DmxPrism(t.attributes);
    DmxCommon(t.attributes);
    LocBoxed(t.attributes);
    return t;
}

ModelTypeMeta MakeServo() {
    ModelTypeMeta t{ "DmxServo", "boxed", std::string(kDmxBoxNote) + "The servo images are drawn in the box.",
                     { "One or more servos, each drawn as a picture that moves. NumServos servos use 1 channel each, or 2 when Bits16 (so DmxChannelCount is NumServos x 1 or 2). "
                       "Each servo's channel, range, pulse limits and pictures are child elements of the record, edited in the desktop's servo dialog; they are not attributes." },
                     {} };
    Add(t.attributes, { Int("NumServos", "Num Servos", "How many servos.").Range(1, 16),
                        Bool("Bits16", "16 Bit", "Each servo uses a coarse + fine channel pair."),
                        Flt("Brightness", "Brightness", "Brightness of the servo pictures, 0..100.").Range(0, 100).Unit("percent"),
                        Int("DmxChannelCount", "# Channels", "Total channels; follows NumServos and Bits16.").Range(1, 512) });
    DmxCommon(t.attributes);
    LocBoxed(t.attributes);
    return t;
}

ModelTypeMeta MakeServo3d(bool threeAxis) {
    ModelTypeMeta t{ threeAxis ? "DmxServo3Axis" : "DmxServo3d", "boxed", std::string(kDmxBoxNote) + "The servo meshes are drawn in the box.",
                     { "Servos that move 3D meshes (each rotating or translating a mesh). Per-servo channels, ranges and mesh files are child elements edited in the desktop dialogs. "
                       "ServoNLinkage / MeshNLinkage attributes say which mesh a servo or mesh follows (\"Mesh 0\" is the first).",
                       "ServoNLinkage and MeshNLinkage exist for each servo and mesh (Servo1Linkage... Mesh3Linkage)." },
                     {} };
    Add(t.attributes, { Int("NumServos", "Servos", "How many servos.").Range(1, 16),
                        Int("NumMotion", "Motion meshes", "How many meshes move with a servo.").Range(1, 16),
                        Int("NumStatic", "Static meshes", "How many meshes stay still.").Range(1, 16),
                        Bool("Bits16", "16 Bit", "Servos use a coarse + fine channel pair."),
                        Flt("Brightness", "Brightness", "Brightness of the meshes, 0..100.").Range(0, 100).Unit("percent"),
                        Int("DmxChannelCount", "# Channels", "Total channels; follows NumServos and Bits16.").Range(1, 512),
                        Str("Servo1Linkage", "Servo 1 linkage", "The mesh servo 1 moves (\"Mesh 0\" = the first). Servo2Linkage... for the others.").Opt(),
                        Str("Mesh1Linkage", "Mesh 1 linkage", "The servo / parent mesh mesh 1 follows. Mesh2Linkage... for the others.").Opt() });
    DmxCommon(t.attributes);
    LocBoxed(t.attributes);
    return t;
}

ModelTypeMeta MakeSkull() {
    ModelTypeMeta t{ "DmxSkull", "boxed", std::string(kDmxBoxNote) + "The skull mesh is drawn in the box.",
                     { "A servo-driven animatronic skull with jaw, pan, tilt, nod, eye up/down and eye left/right, plus optional eye colour. Each part is enabled by a Has* flag; "
                       "each part's channel, range and pulse limits are child elements edited in the desktop's skull dialog. DmxChannelCount follows the enabled parts.",
                       "The *Orient attributes rotate each part's mesh in the preview (degrees)." },
                     {} };
    Add(t.attributes, { Int("DmxChannelCount", "# Channels", "Total channels (1..512); follows the enabled parts.").Range(1, 512),
                        Bool("Bits16", "16 Bit", "Servos use a coarse + fine channel pair."),
                        Bool("MeshOnly", "Mesh Only", "Draw only the skull mesh, not the servo overlay."),
                        Bool("HasJaw", "Has Jaw", "The skull has a jaw servo."), Bool("HasPan", "Has Pan", "Has a pan servo."), Bool("HasTilt", "Has Tilt", "Has a tilt servo."),
                        Bool("HasNod", "Has Nod", "Has a nod servo."), Bool("HasEyeUD", "Has Eye Up/Down", "Has eye up/down servo."), Bool("HasEyeLR", "Has Eye Left/Right", "Has eye left/right servo."),
                        Bool("HasColor", "Has Color", "Has colour (eye) channels."),
                        Int("DmxJawOrient", "Jaw Orientation", "Preview rotation of the jaw mesh.").Range(-360, 360).Unit("degrees"),
                        Int("DmxPanOrient", "Pan Orientation", "Preview rotation of the pan axis.").Range(-360, 360).Unit("degrees"),
                        Int("DmxTiltOrient", "Tilt Orientation", "Preview rotation of the tilt axis.").Range(-360, 360).Unit("degrees"),
                        Int("DmxNodOrient", "Nod Orientation", "Preview rotation of the nod axis.").Range(-360, 360).Unit("degrees"),
                        Int("DmxEyeUDOrient", "Eye Up/Down Orientation", "Preview rotation of the eyes up/down.").Range(-360, 360).Unit("degrees"),
                        Int("DmxEyeLROrient", "Eye Left/Right Orientation", "Preview rotation of the eyes left/right.").Range(-360, 360).Unit("degrees"),
                        Int("DmxEyeBrtChannel", "Eye Brightness Channel", "Channel (1-based) of the eye brightness; 0 for none.").Range(0, 512) });
    DmxColor(t.attributes, false);
    DmxCommon(t.attributes);
    LocBoxed(t.attributes);
    return t;
}

List BuildGroup() {
    List g;
    Add(g, {
        Enum("layout", "Default Layout Style", "The render style the group's Default buffer uses: how the members' lights are put on one grid.",
             { { "minimalGrid", "Minimal Grid: as in the preview, cropped to the group" }, { "grid", "Grid as per preview: the whole preview" },
               { "horizontal", "Horizontal Per Model" }, { "vertical", "Vertical Per Model" },
               { "Horizontal Stack", "Horizontal Stack: models side by side" }, { "Vertical Stack", "Vertical Stack: models one above the other" },
               { "Horizontal Stack - Scaled", "Horizontal Stack - Scaled: models scaled to the same height" }, { "Vertical Stack - Scaled", "Vertical Stack - Scaled: models scaled to the same width" },
               { "Horizontal Per Model/Strand", "Horizontal Per Model/Strand" }, { "Vertical Per Model/Strand", "Vertical Per Model/Strand" },
               { "Single Line", "Single Line: every node in one row" }, { "Overlay - Centered", "Overlay - Centered: models on top of each other" }, { "Overlay - Scaled", "Overlay - Scaled: the same, scaled to one size" },
               { "Single Line Model As A Pixel", "Single Line Model As A Pixel: one pixel per model, in a row" }, { "Default Model As A Pixel", "Default Model As A Pixel: one pixel per model, where it is in the preview" },
               { "perModelDefault", "Per Model Default: the effect is rendered on each model separately" } }),
        Int("GridSize", "Max Grid Size", "The most pixels the group's buffer has across or down. Larger is finer and slower to render.").Range(1, 4000),
        Str("DefaultCamera", "Default Camera", "\"2D\", or the name of a saved 3D camera the group is seen from."),
        Str("LayoutGroup", "Preview", "The layout preview the group belongs to; \"Default\" is the house preview, \"All Previews\" shows it in all of them."),
        Flt("XCentreOffset", "Center Offset X", "Minimal Grid only: moves the buffer's centre across, in thousandths of its width, by adding empty space on one side. For effects that should centre on one member.").Range(-5000, 5000).Opt(),
        Flt("YCentreOffset", "Center Offset Y", "The same up and down, in thousandths of the height.").Range(-5000, 5000).Opt(),
        Bool("centreDefined", "Center Defined", "1 when the centre is the layout point centrex, centrey instead of the offsets, so it stays put as members move.").Opt(),
        Flt("centrex", "Center X", "With centreDefined: the centre, x in the layout (world units).").Opt(),
        Flt("centrey", "Center Y", "With centreDefined: the centre, y in the layout.").Opt(),
        Int("centreMinx", "Center Min X", "The members' extent when the centre was set. Kept by xLights; don't set it.").Opt(),
        Int("centreMiny", "Center Min Y", "As centreMinx, for the bottom.").Opt(),
        Int("centreMaxx", "Center Max X", "As centreMinx, for the right side.").Opt(),
        Int("centreMaxy", "Center Max Y", "As centreMinx, for the top.").Opt(),
        Col("TagColour", "Tag Colour", "A colour for the group in the model list (#rrggbb).").Opt(),
        Bool("Active", "Active", "0 hides the group in the layout.").Opt(),
    });
    return g;
}

std::map<std::string, ModelTypeMeta> BuildTypes() {
    std::map<std::string, ModelTypeMeta> m;
    for (ModelTypeMeta t : { MakeArches(), MakeCandyCanes(), MakeChannelBlock(), MakeCircle(), MakeCube(), MakeCustom(), MakeIcicles(), MakeImage(), MakeLabel(), MakeMatrix(),
                             MakeMultiPoint(), MakePolyLine(), MakeSingleLine(), MakeSphere(), MakeSpinner(), MakeStar(), MakeTree(), MakeWindowFrame(), MakeWreath(),
                             MakeColdSpark(), MakeCO2(), MakeFlame(), MakeFountain(), MakeSmoke(), MakeSnow(), MakeBubble(), MakeLightBar(),
                             MakeFloodlight("DmxFloodlight", "A DMX flood light: a colour (RGBW) fixture with optional shutter. Drawn as a lamp with a beam."),
                             MakeFloodlight("DmxFloodArea", "A DMX flood area light: like a floodlight, drawn as an area."),
                             MakeGeneral(), MakeMovingHead(false), MakeMovingHead(true), MakeServo(), MakeServo3d(false), MakeServo3d(true), MakeSkull() }) {
        const std::string key = t.type;
        m.emplace(key, std::move(t));
    }
    return m;
}

} // namespace

const std::vector<ModelAttrMeta>& CommonModelAttributes() {
    static const List common = BuildCommon();
    return common;
}

const std::vector<ModelAttrMeta>& GroupAttributes() {
    static const List group = BuildGroup();
    return group;
}

const ModelTypeMeta* FindModelTypeMeta(const std::string& type) {
    static const std::map<std::string, ModelTypeMeta> types = BuildTypes();
    // These start as other fixtures but are light bars.
    const bool lightBar = type == "DmxBlinder" || type == "DmxStrobeBar" || type == "DmxMovingBar";
    auto it = types.find(lightBar ? "DmxLightBar" : type);
    return it == types.end() ? nullptr : &it->second;
}

std::string BufferStyleDescription(const std::string& s) {
    static const std::map<std::string, std::string> d = {
        { "Default", "The model's own grid: the layout the editor shows (for a matrix, columns x rows; for a tree, strands x nodes per strand). Effects fill that grid." },
        { "Per Preview", "The lights where they appear in the layout's front view, flattened to a grid and scaled to fit; effects like pictures and text then span the model as seen." },
        { "Per Preview No Offset", "Like Per Preview but not shifted to the model's own corner: positions are measured from the layout origin (used in groups)." },
        { "Single Line", "One row with one pixel per node, in node order." },
        { "As Pixel", "1 x 1: the whole model is one pixel and every node shows it." },
        { "Vertical Per Strand", "One row per strand, each as long as the longest strand." },
        { "Horizontal Per Strand", "One column per strand, each as tall as the longest strand." },
        { "Per Head", "DMX emitters: one pixel per head (brightness is the height, colour the lights, any lit pixel arms or opens the head)." },
        { "Layer Star", "Stars: one row per layer, each as long as the longest layer." },
        { "Line Segments", "Poly lines: one row per segment of the line." },
                { "Stacked X Horizontally", "Cubes and custom models (W x H x D light grid): one slice per position along X, each D wide and H tall, laid side by side in one row. Buffer W*D wide, H tall." },
        { "Stacked Y Horizontally", "One slice per position along Y, each W wide and D tall, laid side by side in one row. Buffer W*H wide, D tall." },
        { "Stacked Z Horizontally", "One slice per position along Z (each layer, W wide and H tall) laid side by side in one row. Buffer W*D wide, H tall. Same as the Default style of these models." },
        { "Stacked X Vertically", "One slice per position along X, each D wide and H tall, stacked one above the other. Buffer D wide, H*W tall." },
        { "Stacked Y Vertically", "One slice per position along Y, each W wide and D tall, stacked one above the other. Buffer W wide, H*D tall." },
        { "Stacked Z Vertically", "One slice per position along Z (each layer, W wide and H tall) stacked one above the other. Buffer W wide, D*H tall." },
        { "Overlaid X", "All the slices along X drawn onto one grid, so nodes that line up along X share a pixel. Buffer D wide, H tall." },
        { "Overlaid Y", "All the slices along Y drawn onto one grid. Buffer W wide, D tall." },
        { "Overlaid Z", "All the layers drawn onto one grid. Buffer W wide, H tall." },
        { "Unique X and Y X", "Like Stacked along X but each slice is offset both across and down, so every node gets its own pixel. Buffer D*W wide, H*W tall." },
        { "Unique X and Y Y", "Each slice along Y offset both across and down so every node has its own pixel. Buffer W*H wide, D*H tall." },
        { "Unique X and Y Z", "Each layer along Z offset both across and down so every node has its own pixel. Buffer W*D wide, H*D tall." },
        { "Left Side", "Cubes: the left face's grid. Buffer D wide, H tall." },
        { "Right Side", "Cubes: the right face's grid. Buffer D wide, H tall." },
        { "Front Side", "Cubes: the front face's grid. Buffer W wide, H tall." },
        { "Top Side", "Cubes: the top face's grid. Buffer W wide, D tall." },
        { "Back Side", "Cubes: the back face's grid. Buffer W wide, H tall." },
        { "Bottom Side", "Cubes: the bottom face's grid. Buffer W wide, D tall." },
    };
    auto it = d.find(s);
    return it == d.end() ? std::string() : it->second;
}

} // namespace SeqAuto
