"""Open, render, save and close the selected sequences (Python version of BatchRenderSequence.lua)."""

import time

import xlights

sequences, high_def = xlights.PromptSequences()
start = time.monotonic()

for seq in sequences:
    result = xlights.RunCommand("openSequence", seq=seq, promptIssues=False, force=True)
    print(f"Render {result.get('seq', seq)}")

    seq_start = time.monotonic()
    result = xlights.RunCommand("renderAll", highdef=high_def)
    print(f"Message: {result.get('msg', '')}")
    print(f"Render elapsed time: {time.monotonic() - seq_start:.2f} seconds for {seq}")

    result = xlights.RunCommand("saveSequence")
    print(f"Save: {result.get('msg', '')}")

    result = xlights.RunCommand("closeSequence", quiet=True, force=True)
    print(result.get("msg", ""))

print(f"Total elapsed time: {time.monotonic() - start:.2f} seconds")
