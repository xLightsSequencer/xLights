/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "AutomationGuide.h"

namespace AutomationGuide {

std::string Instructions(const HasTool& hasTool) {
    std::string s =
        "xLights sequences light shows: effects on rows (models, model groups, submodels) in time with music. Times are "
        "in ms, layer 0 is on top. Use these tools to create, change, review or explain a sequence or a layout.\n"
        "One sequence is open at a time and the user works in it too. Keep their work, and never discard unsaved changes "
        "without asking.";
    if (hasTool("openSequence") && hasTool("newSequence")) {
        s += " openSequence replaces the open one; newSequence needs closeSequence first. Unsaved changes block both: save "
             "them, or pass force if the user agrees to lose them.";
    }
    s +=
        "\n"
        "To make or change effects:\n"
        "1. See what is there: getSequenceSummary, exportLayoutImage (a picture), getModelInfo (sizes, groups, submodels).\n"
        "2. Know the music: getTimingTracks and getSongStructure for what the user marked, getAudioFeatures for loudness, "
        "hits and beats. No tool hears words or names the sections: ask the user when it matters.\n"
        "3. Choose with listEffectTypes, whose reply has a design guide. Take setting keys from describeEffect: a wrong key "
        "is stored without an error and does nothing.\n"
        "4. Edits usually need the user's approval: requestEditSession, poll getEditSession, then pass its session with every edit. "
        "Write many effects per editEffects call. Put a look that models share on their group's row, not on each model; addRows adds "
        "a missing row, and a group belongs above its members (before or index).\n"
        "5. Look at it. A reply that worked says nothing about how it looks: wait for getRenderStatus to be idle (if "
        "incomplete, renderAll once), then exportFrame, and exportClip for motion, around every change. Fix, and look "
        "again.\n"
        "6. getSequenceIssues, then saveSequence if the user wants it saved. Offer a new name when it would replace a "
        "sequence they had; after saving under a new name, request another edit session before the next edit.\n"
        "Show the user one section before doing a whole song, unless they want it finished without them.\n"
        "Change the layout or turn on the real lights (lightsOn) only when asked to.";
    return s;
}

const std::vector<std::string>& DesignGuide() {
    static const std::vector<std::string> guide = {
        "These are defaults. What the user asks for, and the style already in their sequence, come first.",
        "Shape: give each section of the song its own look, calm verses against full choruses, and keep the biggest looks for "
        "the biggest moments. Let hits, drum fills, stops and changes of mood each make something visible happen.",
        "Colour: one or two colours for a whole section. Vary pattern and motion instead of adding colours. "
        "Pictures may use their own.",
        "Unity: one effect shared by many props reads better than a different one on each. Mix in moments where one pattern "
        "crosses the whole display. A group row does both: 'Per Model Default' in B_CHOICE_BufferStyle repeats the effect "
        "inside each member, 'Per Preview' lays one pattern over all of them as they stand in the layout.",
        "Order: a row further down the sequence draws over the rows above it on lights they share. Keep a group's row above its "
        "members' rows; then an effect on a model covers the group's. Black in a picture or video hides the layers under it, and the "
        "rows above on lights they share, unless its Transparent Black setting is on.",
        "Motion: let props spin, chase or sweep in time with the music; keep a plain On for short hits. Slow patterns on few "
        "strands jump a whole strand at a time: compare neighbouring frames, and speed the pattern up or slant it.",
        "Detail: a dense prop (matrix, big tree, wheel) can carry patterns, pictures and effects on its submodels. A single "
        "line of lights shows only chases and colour. Pictures need big simple shapes in full colour; putSequenceMedia "
        "embeds one you made.",
        "Beat: many effects follow a timing track by themselves (the Timing Event types of VU Meter, the timing track "
        "setting of Shape, Shockwave and SingleStrand, value curves of the Timing Track types), so one long effect can "
        "replace one per beat. Use the track of the instrument that leads the section.",
        "Changes: overlap or fade the looks (T_TEXTCTRL_Fadein / T_TEXTCTRL_Fadeout, in seconds) and keep something lit. A "
        "short blackout makes a big hit bigger; a long one looks like a fault.",
        "Singing: Faces needs a face definition, on the model (getFaces) or in the sequence (getSequenceFaces), and a lyric "
        "timing track with phonemes (addTimingTrack with lyrics, then breakdownLyrics). Keep other effects off that model "
        "while it sings.",
        "Comfort: no strobing or repeated flashing of large areas unless the user asks for it. Use floodlights and white "
        "over the whole display briefly: they wash out everything else.",
    };
    return guide;
}

const std::vector<Prompt>& Prompts() {
    static const std::vector<Prompt> prompts = {
        { "sequence_song", "Sequence a song", "Plan and build a light show for a song, section by section, checking pictures of the result.",
          { { "song", "An audio file or a sequence. Default: the open sequence." },
            { "style", "Mood, colours, props to feature, things to avoid." } } },
        { "improve_section", "Improve a section", "Rework one part of the open sequence and compare it before and after.",
          { { "section", "Section name or time range, e.g. 'chorus 1' or '1:02-1:24'." },
            { "change", "What to change, e.g. 'more energy' or 'fewer colours'." } } },
        { "review_sequence", "Review a sequence", "Look through the open sequence and report what to improve, without changing it.",
          { { "focus", "What to look at, e.g. 'the ending' or 'use of the mega tree'." } } },
    };
    return prompts;
}

const Prompt* FindPrompt(const std::string& name) {
    for (const auto& p : Prompts()) {
        if (p.name == name) return &p;
    }
    return nullptr;
}

std::string PromptText(const Prompt& prompt, const std::map<std::string, std::string>& arguments, const HasTool& hasTool) {
    auto arg = [&arguments](const char* name) {
        auto it = arguments.find(name);
        return it == arguments.end() ? std::string() : it->second;
    };
    // The user's own words, on a line of their own.
    auto line = [&arg](const char* label, const char* name) {
        const std::string v = arg(name);
        return v.empty() ? std::string() : std::string(label) + ": " + v + "\n";
    };

    std::string s;
    if (prompt.name == "sequence_song") {
        s = "Create a light show in xLights.\n" + line("Song", "song") + line("Style", "style") + "\n";
        if (hasTool("newSequence")) {
            s += "1. Check getOpenSequence. Work in the open sequence unless I named another song; then use openSequence, or "
                 "for an audio file closeSequence (if one is open) and newSequence. For a new sequence, ask me for a name none "
                 "of my sequences has yet (saveSequence replaces a file without asking) and save under it before you request "
                 "the edit session. If xLights refuses because of unsaved changes, ask me. If nothing is open and I named nothing, "
                 "ask me for a song or a sequence.\n";
        } else {
            s += "1. Check getOpenSequence and work in the open sequence. If none is open, or it isn't the song I named, ask me to "
                 "open the right one.\n";
        }
        s += "2. Study the display: exportLayoutImage, then getModelInfo for the groups and for the biggest props. Note "
             "which props are dense, which are single lines, and which groups and submodels exist.\n"
             "3. Study the song: getTimingTracks, getSongStructure and getAudioFeatures for the whole song. If there are no "
             "sections, propose them from the loudness and ask me to correct the times.\n"
             "4. Send me a short plan: per section its energy, colours, main effect and the props it uses, and which moments "
             "get a big hit. Wait for my answer.\n"
             "5. Once I agree, requestEditSession, store new sections with setSongStructure, and add missing beat or hit tracks "
             "with addAnalysisTimingTrack.\n"
             "6. Build one chorus and the change into it. Wait until getRenderStatus is idle; if it is incomplete, "
             "renderAll once, and tell me if it stays so. Check it with exportFrame and exportClip, fix what looks wrong, and show "
             "me (exportClip can write an mp4). Then build the rest section by section the same way. Repeat a chorus "
             "with copyEffects and vary it.\n"
             "7. Look at the whole song with exportClip sheets, section by section: dark props, long gaps, sudden cuts, too many "
             "colours, looks that never change. Fix them, run getSequenceIssues, and ask me before saving.\n";
    } else if (prompt.name == "improve_section") {
        s = "Improve one part of the open xLights sequence.\n" + line("Section", "section") + line("Change", "change") + "\n"
            "1. Find its times: getSongStructure or the timing tracks. Ask me if they don't say.\n"
            "2. See how it is now. Wait until getRenderStatus is idle; if it is incomplete, renderAll once, and tell me if "
            "it stays so. Then findEffects for the time range, an exportClip sheet, and getAudioFeatures for the music. Keep "
            "the pictures to compare.\n"
            "3. Tell me what is weak and what you will do. Keep what works, and leave the rest of the song alone.\n"
            "4. Get an edit session (requestEditSession) and edit with editEffects in few, labelled steps, so that each can be undone.\n"
            "5. Wait for the render again, then take the same pictures again, the joins to the sections "
            "before and after included. If it is not clearly better, change it or take it back with undoAgentSteps (without an "
            "edit session: undo one step at a time, while getUndoState shows your own label).\n"
            "6. Run getSequenceIssues, show me before and after, and ask before saving.\n";
    } else {
        s = "Review the open xLights sequence. Change nothing.\n" + line("Focus", "focus") + "\n"
            "1. getSequenceSummary, getSongStructure, exportLayoutImage and getAudioFeatures for the whole song.\n"
            "2. Wait until getRenderStatus is idle. If it is incomplete, or the layout was edited after the render, tell me: "
            "pictures can be wrong.\n"
            "3. Look at exportClip sheets of every section and exportFrame at the strongest musical moments. Judge what you see, "
            "not the list of effects.\n"
            "4. Run getSequenceIssues.\n"
            "5. Report what works, then the weaknesses in order of importance, each with its time, the props and one concrete change.\n";
    }
    s += "\nDesign guide:\n";
    for (const auto& g : DesignGuide()) {
        s += "- " + g + "\n";
    }
    return s;
}

} // namespace AutomationGuide
