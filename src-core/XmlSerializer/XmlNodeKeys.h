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

namespace XmlNodeKeys {
    // Model Node Names
    constexpr auto ModelsNodeName      = "models";
    constexpr auto ModelNodeName       = "model";
    constexpr auto ExportedAttribute   = "exported";
    constexpr auto RGBEffectsAttribute = "rgb_effects";
    constexpr auto DimmingCurveName    = "dimmingCurve";

    // Model Set Node Names
    constexpr auto ModelSetsNodeName        = "modelSets";
    constexpr auto ModelSetNodeName         = "modelSet";
    constexpr auto ModelSetModelsAttribute  = "models";

    // View Object Node Names
    constexpr auto ViewObjectsNodeName = "view_objects";
    constexpr auto ViewObjectNodeName  = "view_object";
    

    // Common BaseObject Attributes
    constexpr auto NameAttribute        = "name";
    constexpr auto StateNameAttribute   = "Name";
    constexpr auto DisplayAsAttribute   = "DisplayAs";
    constexpr auto LayoutGroupAttribute = "LayoutGroup";
    constexpr auto FromBaseAttribute    = "FromBase";

    // Shared (by some) Attributes
    constexpr auto ArcAttribute            = "Arc";
    constexpr auto AlternateNodesAttribute = "AlternateNodes";
    constexpr auto BrightnessAttribute     = "Brightness";
    constexpr auto LayerSizesAttribute     = "LayerSizes";
    constexpr auto ZigZagAttribute         = "ZigZag";
    constexpr auto CustomColorsAttribute   = "CustomColors";
    constexpr auto TypeAttribute           = "type";
    constexpr auto StateTypeAttribute      = "Type";
    constexpr auto ReverseAttribute        = "Reverse";
    constexpr auto PointDataAttribute      = "PointData";

    // Legacy attribute names.   Supported for reading older files, but not written
    constexpr auto Parm1Attribute           = "parm1";      // Legacy - used only for reading old files
    constexpr auto Parm2Attribute           = "parm2";      // Legacy - used only for reading old files
    constexpr auto Parm3Attribute           = "parm3";      // Legacy - used only for reading old files
    constexpr auto CReverseAttribute        = "reverse";    // Legacy - used only for reading old files
    constexpr auto StarSizesAttribute       = "starSizes";  // Legacy - used only for reading old files
    constexpr auto CZigZagAttribute         = "zigZag";     // Legacy - used only for reading old files
    constexpr auto CArcAttribute            = "arc";        // Legacy - used only for reading old files
    constexpr auto DCBrightnessAttribute    = "brightness"; // Legacy - used only for reading old files

    // Common Model Attributes
    constexpr auto StartSideAttribute       = "StartSide";
    constexpr auto DirAttribute             = "Dir";

    // Model-specific parameter attributes (replace generic parm1/parm2/parm3)
    // Common across multiple model types
    constexpr auto NumStringsAttribute       = "NumStrings";
    constexpr auto NodesPerStringAttribute   = "NodesPerString";
    constexpr auto LightsPerNodeAttribute    = "LightsPerNode";
    constexpr auto StrandsPerStringAttribute = "StrandsPerString";
    constexpr auto MatrixStrandsAttribute    = "MatrixStrands";
    constexpr auto MatrixStrandPixelsAttribute = "MatrixStrandPixels";

    // Arches
    constexpr auto NumArchesAttribute        = "NumArches";
    constexpr auto NodesPerArchAttribute     = "NodesPerArch";

    // Candy Cane
    constexpr auto NumCanesAttribute         = "NumCanes";
    constexpr auto NodesPerCaneAttribute     = "NodesPerCane";

    // Channel Block
    constexpr auto NumChannelsAttribute      = "NumChannels";

    // Cube (grid dimensions)
    constexpr auto CubeWidthAttribute        = "CubeWidth";
    constexpr auto CubeHeightAttribute       = "CubeHeight";
    constexpr auto CubeDepthAttribute        = "CubeDepth";

    // Custom Model (grid dimensions)
    constexpr auto CustomWidthAttribute      = "CustomWidth";
    constexpr auto CustomHeightAttribute     = "CustomHeight";

    // DMX
    constexpr auto DmxChannelCountAttribute  = "DmxChannelCount";

    // Spinner
    constexpr auto NodesPerArmAttribute      = "NodesPerArm";
    constexpr auto ArmsPerStringAttribute    = "ArmsPerString";

    // Star
    constexpr auto StarPointsAttribute       = "StarPoints";

    // Window Frame
    constexpr auto TopNodesAttribute         = "TopNodes";
    constexpr auto SideNodesAttribute        = "SideNodes";
    constexpr auto BottomNodesAttribute      = "BottomNodes";
    constexpr auto AdvancedAttribute        = "Advanced";
    constexpr auto AntialiasAttribute       = "Antialias";
    constexpr auto PixelSizeAttribute       = "PixelSize";
    constexpr auto StringTypeAttribute      = "StringType";
    constexpr auto RGBWHandleAttribute      = "RGBWHandling";
    constexpr auto TransparencyAttribute    = "Transparency";
    constexpr auto BTransparencyAttribute   = "BlackTransparency";
    constexpr auto StartChannelAttribute    = "StartChannel";
    constexpr auto NodeNamesAttribute       = "NodeNames";
    constexpr auto StrandNamesAttribute     = "StrandNames";
    constexpr auto ShadowModelAttribute     = "ShadowModelFor";
    constexpr auto MotionParentAttribute    = "MotionParent";
    constexpr auto MotionParentPartAttribute = "MotionParentPart";
    constexpr auto ControllerAttribute      = "Controller";
    constexpr auto VisibilityAttribute      = "Visibility";
    constexpr auto ShowLabelAttribute       = "ShowLabel";
    constexpr auto LabelSizeAttribute       = "LabelSize";
    constexpr auto xlightsVersionAttr       = "SourceVersion";
    constexpr auto versionNumberAttribute   = "versionNumber";
    constexpr auto ActiveAttribute          = "Active";
    constexpr auto DescriptionAttribute     = "Description";
    constexpr auto TagColourAttribute       = "TagColour";
    constexpr auto XLVersionAttribute       = "xLightsVersion";
    constexpr auto SettingsAttribute        = "settings";
    constexpr auto CustomColorAttribute     = "CustomColor";
    constexpr auto ModelBrightnessAttribute = "ModelBrightness";
    constexpr auto LowDefinitionAttribute   = "LowDefinition";
    constexpr auto ModelChainAttribute      = "ModelChain";
    constexpr auto AliasesAttribute         = "Aliases";
    constexpr auto AliasNodeName            = "alias";
    constexpr auto StrandsAttribute         = "Strands";

    // Common SubModel Attributes
    constexpr auto SubModelNodeName        = "subModel";
    constexpr auto LayoutAttribute         = "layout";
    constexpr auto SMTypeAttribute         = "type";
    constexpr auto BufferStyleAttribute    = "bufferstyle";
    constexpr auto SubBufferAttribute      = "subBuffer";
    constexpr auto LineAttribute           = "line";

    // ModelGroup
    constexpr auto GroupNodeName            = "modelGroup";
    constexpr auto GroupsNodeName           = "modelGroups";
    constexpr auto mgSelectedAttribute      = "selected";
    constexpr auto mgGridSizeAttribute      = "GridSize";
    constexpr auto mgCentreMinxAttribute    = "centreMinx";
    constexpr auto mgCentreMinyAttribute    = "centreMiny";
    constexpr auto mgCentreMaxxAttribute    = "centreMaxx";
    constexpr auto mgCentreMaxyAttribute    = "centreMaxy";
    constexpr auto mgModelsAttribute        = "models";
    constexpr auto mgCentrexAttribute       = "centrex";
    constexpr auto mgCentreyAttribute       = "centrey";
    constexpr auto mgCentreDefinedAttribute = "centreDefined";
    constexpr auto mgxCentreOffsetAttribute = "XCentreOffset";
    constexpr auto mgyCentreOffsetAttribute = "YCentreOffset";
    constexpr auto mgDefaultCameraAttribute = "DefaultCamera";

    // Size/Position Attributes
    constexpr auto WorldPosXAttribute = "WorldPosX";
    constexpr auto WorldPosYAttribute = "WorldPosY";
    constexpr auto WorldPosZAttribute = "WorldPosZ";
    constexpr auto ScaleXAttribute    = "ScaleX";
    constexpr auto ScaleYAttribute    = "ScaleY";
    constexpr auto ScaleZAttribute    = "ScaleZ";
    constexpr auto RotateXAttribute   = "RotateX";
    constexpr auto RotateYAttribute   = "RotateY";
    constexpr auto RotateZAttribute   = "RotateZ";
    constexpr auto WidthAttribute     = "Width";
    constexpr auto HeightAttribute    = "Height";
    constexpr auto DepthAttribute     = "Depth";
    constexpr auto OffsetXAttribute   = "OffsetX";
    constexpr auto OffsetYAttribute   = "OffsetY";
    constexpr auto OffsetZAttribute   = "OffsetZ";

    // Dimensions Attributes
    constexpr auto DimNodeName        = "dimensions";
    constexpr auto DimUnitsAttribute  = "units";
    constexpr auto DimWidthAttribute  = "width";
    constexpr auto DimHeightAttribute = "height";
    constexpr auto DimDepthAttribute  = "depth";

    // Model Screen Location Attributes
    constexpr auto LockedAttribute = "Locked";

    // TwoPoint Screen Location Attributes
    constexpr auto X2Attribute = "X2";
    constexpr auto Y2Attribute = "Y2";
    constexpr auto Z2Attribute = "Z2";

    // ThreePoint Screen Location Attributes
    constexpr auto AngleAttribute = "Angle";
    constexpr auto ShearAttribute = "Shear";

    // DMX Moving Head Attributes
    constexpr auto DmxColorTypeAttribute   = "DmxColorType";
    constexpr auto DmxBeamYOffsetAttribute = "DmxBeamYOffset";
    constexpr auto DmxBeamLengthAttribute  = "DmxBeamLength";
    constexpr auto DmxBeamWidthAttribute   = "DmxBeamWidth";    // old MH model
    constexpr auto DmxStyleAttribute       = "DmxStyle";        // old MH model
    constexpr auto HideBodyAttribute       = "HideBody";        // old MH model

    // DMX Emitter (fountain, cold spark, ...) Attributes
    constexpr auto EmitterHeadsAttribute          = "EmitterHeads";
    constexpr auto EmitterHeight16BitAttribute    = "EmitterHeight16Bit";
    constexpr auto EmitterChannelLayoutAttribute  = "EmitterChannelLayout";
    constexpr auto EmitterArrangementAttribute    = "EmitterArrangement";
    constexpr auto EmitterReverseNumberingAttribute = "EmitterReverseNumbering";
    constexpr auto EmitterPoolAttribute           = "EmitterPool";
    constexpr auto EmitterMaxHeightAttribute      = "EmitterMaxHeight";
    constexpr auto EmitterHeightGammaAttribute    = "EmitterHeightGamma";
    constexpr auto EmitterHeightStartAttribute    = "EmitterHeightStart";
    constexpr auto EmitterHeightMaxAttribute      = "EmitterHeightMax";
    constexpr auto EmitterResponseAttribute       = "EmitterResponse";
    constexpr auto EmitterSprayAngleAttribute     = "EmitterSprayAngle";
    constexpr auto EmitterFixedTiltAttribute      = "EmitterFixedTilt";
    constexpr auto EmitterFixedPanAttribute       = "EmitterFixedPan";
    constexpr auto EmitterAimPatternAttribute     = "EmitterAimPattern";
    constexpr auto EmitterPanChannelAttribute     = "EmitterPanChannel";
    constexpr auto EmitterTiltChannelAttribute    = "EmitterTiltChannel";
    constexpr auto EmitterPanRangeAttribute       = "EmitterPanRange";
    constexpr auto EmitterTiltRangeAttribute      = "EmitterTiltRange";
    constexpr auto EmitterMotionResponseAttribute = "EmitterMotionResponse";
    constexpr auto EmitterAllowPixelFireAttribute = "EmitterAllowPixelFire";
    constexpr auto EmitterArmModeAttribute        = "EmitterArmMode";
    constexpr auto EmitterArmLayoutAttribute      = "EmitterArmLayout";
    constexpr auto EmitterArmAddressAttribute     = "EmitterArmAddress";
    constexpr auto EmitterFanAttribute            = "EmitterFan";
    constexpr auto EmitterFanModeAttribute        = "EmitterFanMode";
    constexpr auto EmitterFanLevelAttribute       = "EmitterFanLevel";
    constexpr auto EmitterFanMinAttribute         = "EmitterFanMin";
    constexpr auto EmitterDropHeightAttribute     = "EmitterDropHeight";
    constexpr auto FountainValveAttribute         = "FountainValve";
    constexpr auto FountainMinValveCycleAttribute = "FountainMinValveCycle";
    constexpr auto FountainMinPumpRestartAttribute = "FountainMinPumpRestart";
    constexpr auto FountainColorAttribute         = "FountainColor";
    constexpr auto FountainStreamAttribute        = "FountainStream";
    constexpr auto FountainSplashAttribute        = "FountainSplash";
    constexpr auto FountainFallResponseAttribute  = "FountainFallResponse";
    constexpr auto FountainInstantRiseAttribute   = "FountainInstantRise";
    constexpr auto FountainPumpDelayAttribute     = "FountainPumpDelay";
    constexpr auto FountainCenterHeightAttribute  = "FountainCenterHeight";
    constexpr auto ColdSparkArmAttribute          = "ColdSparkArm";
    constexpr auto ColdSparkBurnTimeAttribute     = "ColdSparkBurnTime";
    constexpr auto ColdSparkWarmUpAttribute       = "ColdSparkWarmUp";
    constexpr auto ColdSparkArmMinAttribute       = "ColdSparkArmMin";
    constexpr auto ColdSparkArmMaxAttribute       = "ColdSparkArmMax";
    constexpr auto ColdSparkArmOnAttribute        = "ColdSparkArmOn";
    constexpr auto ColdSparkFireModeAttribute     = "ColdSparkFireMode";
    constexpr auto ColdSparkMinTriggerAttribute   = "ColdSparkMinTrigger";
    constexpr auto ColdSparkMaxFireAttribute      = "ColdSparkMaxFire";
    constexpr auto ColdSparkMinGapAttribute       = "ColdSparkMinGap";
    constexpr auto ColdSparkIgnitionAttribute     = "ColdSparkIgnition";
    constexpr auto SmokeStyleAttribute            = "SmokeStyle";
    constexpr auto SmokeMaxRunAttribute           = "SmokeMaxRun";
    constexpr auto SnowMaxRunAttribute            = "SnowMaxRun";
    constexpr auto BubbleLightsAttribute          = "BubbleLights";
    constexpr auto BubbleSizeAttribute            = "BubbleSize";
    constexpr auto BubbleMaxRunAttribute          = "BubbleMaxRun";
    constexpr auto LightBarColumnsAttribute       = "LightBarColumns";
    constexpr auto LightBarRowsAttribute          = "LightBarRows";
    constexpr auto LightBarCellChannelsAttribute  = "LightBarCellChannels";
    constexpr auto LightBarBeforeAttribute        = "LightBarChannelsBefore";
    constexpr auto LightBarAfterAttribute         = "LightBarChannelsAfter";
    constexpr auto LightBarCellLayoutAttribute    = "LightBarCellLayout";
    constexpr auto LightBarStartCornerAttribute   = "LightBarStartCorner";
    constexpr auto LightBarZigZagAttribute        = "LightBarZigZag";
    constexpr auto LightBarWhiteModeAttribute     = "LightBarWhiteMode";
    constexpr auto LightBarDimmerLevelAttribute   = "LightBarDimmerLevel";
    constexpr auto LightBarMaxFlashRateAttribute  = "LightBarMaxFlashRate";
    constexpr auto LightBarTiltRangeAttribute     = "LightBarTiltRange";
    constexpr auto LightBarTiltTravelAttribute    = "LightBarTiltTravel";
    constexpr auto LightBarTiltHoldAttribute      = "LightBarTiltHold";
    constexpr auto LightBarZoomAt0Attribute       = "LightBarZoomAt0";
    constexpr auto LightBarZoomAt255Attribute     = "LightBarZoomAt255";
    constexpr auto LightBarZoomHoldAttribute      = "LightBarZoomHold";
    constexpr auto BubbleHazeAttribute            = "BubbleHaze";
    constexpr auto BubbleHazePixelsAttribute      = "BubbleHazePixels";
    constexpr auto BubbleHazeWarmUpAttribute      = "BubbleHazeWarmUp";
    constexpr auto CO2MinValveCycleAttribute      = "CO2MinValveCycle";
    constexpr auto CO2MaxBlastAttribute           = "CO2MaxBlast";
    constexpr auto FlameFireModeAttribute         = "FlameFireMode";
    constexpr auto FlameSafetyAttribute           = "FlameSafety";
    constexpr auto FlameSafetyMinAttribute        = "FlameSafetyMin";
    constexpr auto FlameSafetyMaxAttribute        = "FlameSafetyMax";
    constexpr auto FlameSafetyOnAttribute         = "FlameSafetyOn";
    constexpr auto FlameStyleAttribute            = "FlameStyle";
    constexpr auto FlameBurnOffAttribute          = "FlameBurnOff";
    constexpr auto FlameRiseAttribute             = "FlameRise";
    constexpr auto FlameMaxBurnAttribute          = "FlameMaxBurn";
    constexpr auto FlameMaxDutyAttribute          = "FlameMaxDuty";
    constexpr auto FlameRequireSafetyAttribute    = "FlameRequireSafety";
    constexpr auto FlameMaxBurnAllAttribute       = "FlameMaxBurnAll";

    // DmxColorAbilityRGB Attributes
    constexpr auto DmxRedChannelAttribute   = "DmxRedChannel";
    constexpr auto DmxGreenChannelAttribute = "DmxGreenChannel";
    constexpr auto DmxBlueChannelAttribute  = "DmxBlueChannel";
    constexpr auto DmxWhiteChannelAttribute = "DmxWhiteChannel";

    // DmxColorAbilityWheel Attributes
    constexpr auto DmxColorWheelChannelAttribute = "DmxColorWheelChannel";
    constexpr auto DmxDimmerChannelAttribute     = "DmxDimmerChannel";
    constexpr auto DmxColorWheelColorAttribute   = "DmxColorWheelColor";
    constexpr auto DmxColorWheelDelayAttribute   = "DmxColorWheelDelay";
    constexpr auto DmxColorWheelDMXAttribute     = "DmxColorWheelDMX";

    // DmxPresetAbility Attributes
    constexpr auto DmxPresetChannelAttribute = "DmxPresetChannel";
    constexpr auto DmxPresetValueAttribute   = "DmxPresetValue";
    constexpr auto DmxPresetDescAttribute    = "DmxPresetDesc";

    // DmxShutterAbility Attributes
    constexpr auto DmxShutterChannelAttribute = "DmxShutterChannel";
    constexpr auto DmxShutterOpenAttribute    = "DmxShutterOpen";
    constexpr auto DmxShutterOnValueAttribute = "DmxShutterOnValue";
    // indexed 0..: DmxShutterRangeType0, DmxShutterRangeMin0, ...
    constexpr auto DmxShutterRangeTypeAttribute = "DmxShutterRangeType";
    constexpr auto DmxShutterRangeMinAttribute  = "DmxShutterRangeMin";
    constexpr auto DmxShutterRangeMaxAttribute  = "DmxShutterRangeMax";
    constexpr auto DmxShutterRangeFromAttribute = "DmxShutterRangeFrom";
    constexpr auto DmxShutterRangeToAttribute   = "DmxShutterRangeTo";

    // DmxOpticsAbility Attributes: "Dmx" + Zoom/Iris/Focus/Frost + one of these
    constexpr auto DmxOpticsChannelSuffix     = "Channel";
    constexpr auto DmxOpticsFineChannelSuffix = "FineChannel";
    constexpr auto DmxOpticsDmxMinSuffix      = "DmxMin";
    constexpr auto DmxOpticsDmxMaxSuffix      = "DmxMax";
    constexpr auto DmxOpticsFromSuffix        = "From";
    constexpr auto DmxOpticsToSuffix          = "To";
    constexpr auto DmxFocusSharpAttribute     = "DmxFocusSharp";

    // DmxGoboAbility Attributes: "DmxGobo1"/"DmxGobo2" + one of these. Slot,
    // shake and rotation entries are indexed 0..: DmxGobo1Slot0Name, ...
    constexpr auto DmxGoboChannelSuffix         = "Channel";
    constexpr auto DmxGoboRotationChannelSuffix = "RotationChannel";
    constexpr auto DmxGoboRotationFineSuffix    = "RotationFineChannel";
    constexpr auto DmxGoboSlotPart              = "Slot";
    constexpr auto DmxGoboShakePart             = "Shake";
    constexpr auto DmxGoboRotationPart          = "Rotation";
    constexpr auto DmxGoboNameSuffix            = "Name";
    constexpr auto DmxGoboImageSuffix           = "Image";
    constexpr auto DmxGoboMinSuffix             = "Min";
    constexpr auto DmxGoboMaxSuffix             = "Max";
    constexpr auto DmxGoboFromSuffix            = "From";
    constexpr auto DmxGoboToSuffix              = "To";
    constexpr auto DmxGoboTypeSuffix            = "Type";
    constexpr auto DmxGoboShakeSlotSuffix       = "Slot"; // 1-based slot number

    // DmxPrismAbility Attributes: "DmxPrism" + the gobo suffixes above (Channel,
    // RotationChannel, Slot<i>Name/Min/Max, Rotation<i>Type/...) plus these.
    constexpr auto DmxPrismPrefix               = "DmxPrism";
    constexpr auto DmxPrismFacetsSuffix         = "Facets";
    constexpr auto DmxPrismLinearSuffix         = "Linear";

    // DmxColorAbilityWheel split colours and scroll ranges
    // (DmxColorWheelScroll<i>Min/Max/From/To, From/To in wheel turns per minute)
    constexpr auto DmxColorWheelSplitAttribute  = "DmxColorWheelSplit";
    constexpr auto DmxColorWheelScrollPart      = "DmxColorWheelScroll";

    // DmxDimmerAbility Attributes
    constexpr auto MhDimmerChannelAttribute = "MhDimmerChannel";

    // DmxColorAbilityCMY Attributes
    constexpr auto DmxCyanChannelAttribute    = "DmxCyanChannel";
    constexpr auto DmxMagentaChannelAttribute = "DmxMagentaChannel";
    constexpr auto DmxYellowChannelAttribute  = "DmxYellowChannel";

    // DmxMovingHeadComm Attributes
    constexpr auto DmxFixtureAttribute = "DmxFixture";

    // DmxMotor Attributes
    constexpr auto ChannelCoarseAttribute = "ChannelCoarse";
    constexpr auto ChannelFineAttribute   = "ChannelFine";
    constexpr auto MinLimitAttribute      = "MinLimit";
    constexpr auto MaxLimitAttribute      = "MaxLimit";
    constexpr auto RangeOfMotionAttribute = "RangeOfMotion";
    constexpr auto OrientZeroAttribute    = "OrientZero";
    constexpr auto OrientHomeAttribute    = "OrientHome";
    constexpr auto SlewLimitAttribute     = "SlewLimit";
    constexpr auto SpeedChannelAttribute  = "SpeedChannel";
    constexpr auto UpsideDownAttribute    = "UpsideDown";

    // Servo Model
    //  TBC

    // Controller Attributes
    constexpr auto CtrlConnectionName       = "ControllerConnection";
    constexpr auto ChannelAttribute         = "channel";
    constexpr auto ProtocolAttribute        = "Protocol";
    constexpr auto ProtocolSpeedAttribute   = "Speed";
    constexpr auto LORPortPixelsAttribute   = "LORPortPixels";
    constexpr auto PortAttribute            = "Port";
    constexpr auto StartNullAttribute       = "nullNodes";
    constexpr auto EndNullAttribute         = "endNullNodes";
    constexpr auto GammaAttribute           = "gamma";
    constexpr auto ColorOrderAttribute      = "colorOrder";
    constexpr auto GroupCountAttribute      = "groupCount";

    // Smart Remote Attributes
    constexpr auto SmartRemoteAttribute     = "SmartRemote";
    constexpr auto SmartRemoteTypeAttribute = "SmartRemoteType";
    constexpr auto SRCascadeOnPortAttribute = "SRCascadeOnPort";
    constexpr auto SRMaxCascadeAttribute    = "SRMaxCascade";
    constexpr auto SmartRemoteTsAttribute   = "ts";

    // Mesh Attributes
    constexpr auto ObjFileAttribute    = "ObjFile";
    constexpr auto MeshOnlyAttribute   = "MeshOnly";

    // Arch Attributes
    constexpr auto HollowAttribute = "Hollow";
    constexpr auto GapAttribute    = "Gap";
    constexpr auto ArchesSkewAttribute = "ArchesSkew";

    // Candy Canes
    constexpr auto CCHeightAttribute  = "CandyCaneHeight";
    constexpr auto CCReverseAttribute = "CandyCaneReverse";
    constexpr auto CCSticksAttribute  = "CandyCaneSticks";
    constexpr auto CCSkewAttribute  = "CandyCaneSkew";

    // Channel Block Model
    constexpr auto ChannelColorAttribute =  "ChannelProperties.ChannelColor";

    // Circle Model
    constexpr auto InsideOutAttribute      = "InsideOut";
    constexpr auto CircleSizesAttribute    = "circleSizes";
    constexpr auto CenterPercentAttribute  = "centerPercent";

    // Cube
    constexpr auto StyleAttribute          = "Style";
    constexpr auto CubeStartAttribute      = "Start";
    constexpr auto CubeStringsAttribute    = "Strings";
    constexpr auto StrandPerLineAttribute  = "StrandPerLine";
    constexpr auto StrandPerLayerAttribute = "StrandPerLayer";
    constexpr auto CubeShapeAttribute      = "CubeShape";
    constexpr auto CubeHollowAttribute     = "CubeHollow";
    constexpr auto CubeRowOffsetAttribute  = "CubeRowOffset";

    // Custom Model
    constexpr auto CustomModelAttribute    = "CustomModel";
    constexpr auto CustomModelCmpAttribute = "CustomModelCompressed";
    constexpr auto NodesAttribute          = "Nodes";
    constexpr auto PixelTypeAttribute      = "PixelType";
    constexpr auto PixelSpacingAttribute   = "PixelSpacing";
    constexpr auto PixelCountAttribute     = "PixelCount";
    constexpr auto PixelAttribute          = "Pixel";
    constexpr auto BkgLightnessAttribute   = "CustomBkgLightness";
    constexpr auto BkgImageAttribute       = "CustomBkgImage";
    constexpr auto BkgScaleAttribute       = "CustomBkgScale";
    constexpr auto BkgBrightnessAttribute  = "CustomBkgBrightness";
    constexpr auto BkgTransparencyAttribute = "CustomBkgTransparency";
    constexpr auto BkgAttribute            = "Bkg";
    constexpr auto CMDepthAttribute        = "Depth";
    constexpr auto CustomStringsAttribute  = "CustomStrings";

    // Dimming Curves
    constexpr auto DimmingNodeName = "dimmingCurve";

    // Image Model
    constexpr auto ImageAttribute         = "Image";
    constexpr auto BlackAttribute         = "Black";
    constexpr auto ChainAttribute         = "Chain";
    constexpr auto WhiteAsAlphaAttribute  = "WhiteAsAlpha";
    constexpr auto OffBrightnessAttribute = "OffBrightness";

    // Label Model
    constexpr auto LabelTextAttribute      = "LabelText";
    constexpr auto LabelFontSizeAttribute  = "LabelFontSize";
    constexpr auto LabelTextColorAttribute = "LabelTextColor";

    // Icicles Model
    constexpr auto DropPatternAttribute = "DropPattern";

    // Matrix
    constexpr auto VertMatrixAttribute    = "Vertical";
    constexpr auto NoZigZagAttribute      = "NoZig";

    // MultiPoint Model
    constexpr auto MultiStringsAttribute  = "MultiStrings";

    // Poly Line Model
    constexpr auto NumPointsAttribute    = "NumPoints";
    constexpr auto cPointDataAttribute   = "cPointData";
    constexpr auto SegsExpandedAttribute = "SegsExpanded";
    constexpr auto ModelHeightAttribute  = "ModelHeight";
    constexpr auto PolyStringsAttribute  = "PolyStrings";

    // Sphere
    constexpr auto DegreesAttribute  = "Degrees";
    constexpr auto StartLatAttribute = "StartLatitude";
    constexpr auto EndLatAttribute   = "EndLatitude";

    // Spinner Model
    constexpr auto StartAngleAttribute = "StartAngle";
    constexpr auto AlternateAttribute  = "Alternate";

    // Star Model
    constexpr auto StarStartLocationAttribute = "StarStartLocation";
    constexpr auto StarRatioAttribute         = "starRatio";
    constexpr auto StarCenterPercentAttribute = "starCenterPercent";

    // Tree Model
    constexpr auto TreeBottomTopRatioAttribute  = "TreeBottomTopRatio";
    constexpr auto TreePerspectiveAttribute     = "TreePerspective";
    constexpr auto TreeRotationAttribute        = "TreeRotation";
    constexpr auto TreeSpiralRotationsAttribute = "TreeSpiralRotations";
    constexpr auto StrandDirAttribute           = "StrandDir";
    constexpr auto exportFirstStrandAttribute   = "exportFirstStrand";
    constexpr auto TreeTypeAttribute            = "TreeType";
    constexpr auto TreeDegreesAttribute         = "TreeDegrees";
    
    // Window Frame Model
    constexpr auto RotationAttribute = "Rotation";

    // States
    constexpr auto StateNodeName = "stateInfo";
    
    // Faces
    constexpr auto FaceNodeName = "faceInfo";

    // WIP
    // constexpr auto Attribute = "";

    //Layout Groups
    constexpr auto BackgroundImageAttribute      = "backgroundImage";
    constexpr auto BackgroundBrightnessAttribute = "backgroundBrightness";
    constexpr auto BackgroundAlphaAttribute      = "backgroundAlpha";
    constexpr auto ScaleImageAttribute           = "scaleImage";
     
    // View_Object
    constexpr auto GridLineSpacingAttribute = "GridLineSpacing";
    constexpr auto GridWidthAttribute       = "GridWidth";
    constexpr auto GridHeightAttribute      = "GridHeight";
    constexpr auto UnitsAttribute           = "Units";
    constexpr auto LengthAttribute          = "Length";
    constexpr auto TerrainLineAttribute     = "TerrianLineSpacing";     //fix spelling in v8
    constexpr auto TerrainWidthAttribute    = "TerrianWidth";           //fix spelling in v8
    constexpr auto TerrainDepthAttribute    = "TerrianDepth";           //fix spelling in v8
    constexpr auto TerrainBrushAttribute    = "TerrianBrushSize";       //fix spelling in v8
    constexpr auto GridColorAttribute       = "gridColor";
    constexpr auto HideGridAttribute        = "HideGrid";
    constexpr auto HideImageAttribute       = "HideImage";
    constexpr auto ObjAttribute             = "ObjFile";

    //Settings
    constexpr auto ValueAttribute = "value";

    //Colors
    //Already does it in ColorManager.cpp ColorManager::Save()
    constexpr auto RedAttribute   = "Red";
    constexpr auto GreenAttribute = "Green";
    constexpr auto BlueAttribute  = "Blue";

    // Effect Version
    constexpr auto VersionAttribute = "version";

    // Previews
    constexpr auto ModelsAttribute = "models";

    // Group - already done

    // Perspectives
    constexpr auto CurrentAttribute  = "current";

    // ViewPoint
    constexpr auto posXAttribute     = "posX";
    constexpr auto posYAttribute     = "posY";
    constexpr auto posZAttribute     = "posZ";
    constexpr auto angleXAttribute   = "angleX";
    constexpr auto angleYAttribute   = "angleY";
    constexpr auto angleZAttribute   = "angleZ";
    constexpr auto distanceAttribute = "distance";
    constexpr auto zoomAttribute     = "zoom";
    constexpr auto panXAttribute     = "panx";
    constexpr auto panYAttribute     = "pany";
    constexpr auto panZAttribute     = "panz";
    constexpr auto zoomXAttribute    = "zoom_corrx";
    constexpr auto zoomYAttribute    = "zoom_corry";
    constexpr auto is3DAttribute     = "is_ed";

    // Model Types
    constexpr auto ArchesType           = "Arches";
    constexpr auto CandyCaneType        = "Candy Canes";
    constexpr auto ChannelBlockType     = "Channel Block";
    constexpr auto CircleType           = "Circle";
    constexpr auto CubeType             = "Cube";
    constexpr auto CustomType           = "Custom";
    constexpr auto DmxMovingHeadType    = "DmxMovingHead";
    constexpr auto DmxMovingHeadAdvType = "DmxMovingHeadAdv";
    constexpr auto DmxFloodAreaType     = "DmxFloodArea";
    constexpr auto DmxFloodlightType    = "DmxFloodlight";
    constexpr auto DmxFountainType      = "DmxFountain";
    constexpr auto DmxColdSparkType     = "DmxColdSpark";
    constexpr auto DmxFlameType         = "DmxFlame";
    constexpr auto DmxCO2Type           = "DmxCO2";
    constexpr auto DmxSmokeType         = "DmxSmoke";
    constexpr auto DmxSnowType          = "DmxSnow";
    constexpr auto DmxBubbleType        = "DmxBubble";
    constexpr auto DmxLightBarType      = "DmxLightBar";
    constexpr auto DmxGeneralType       = "DmxGeneral";
    constexpr auto DmxServoType         = "DmxServo";
    constexpr auto DmxServo3dType       = "DmxServo3d";
    constexpr auto DmxSkullType         = "DmxSkull";
    constexpr auto IciclesType          = "Icicles";
    constexpr auto ImageType            = "Image";
    constexpr auto LabelType            = "Label";
    constexpr auto MatrixType           = "Matrix";
    constexpr auto ModelGroupType       = "ModelGroup";
    constexpr auto MultiPointType       = "MultiPoint";
    constexpr auto SingleLineType       = "Single Line";
    constexpr auto PolyLineType         = "Poly Line";
    constexpr auto SphereType           = "Sphere";
    constexpr auto SpinnerType          = "Spinner";
    constexpr auto StarType             = "Star";
    constexpr auto TreeType             = "Tree";
    constexpr auto WindowType           = "Window Frame";
    constexpr auto WreathType           = "Wreath";

    // ViewObject Types
    constexpr auto GridlinesType    = "Gridlines";
    constexpr auto TerrainType      = "Terrain";
    constexpr auto TerrianType      = "Terrian"; // Wrong spelling from old xLights, readable for compatibility
    constexpr auto MeshType         = "Mesh";
    constexpr auto RulerType        = "Ruler";
    constexpr auto ControllerObjectType = "Controller";

    //Extra Types
    constexpr auto EffectsType      = "effects";
    constexpr auto ViewsType        = "views";
    constexpr auto PalettesType     = "palettes";
    constexpr auto LayoutGroupsType = "layoutGroups";
    constexpr auto PerspectivesType = "perspectives";
    constexpr auto SettingsType     = "settings";
    constexpr auto ColorsType       = "colors";
    constexpr auto ViewPointsType   = "Viewpoints";
}; // end namespace XmlNodeKeys
