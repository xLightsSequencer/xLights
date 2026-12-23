-- Script to Check Sequence, for the selected sequences.
-- Opens a browser tab with the Check Sequence report for each sequence.

seqs = PromptSequences()
for i,seq in ipairs(seqs) do
    properties = {}
    properties['seq'] = seq
    properties['promptIssues'] = 'false'
    result = RunCommand('checkSequence', properties)
    Log(result['msg'])
    if result['output'] == nil then
        -- Refused or failed (the msg says why), so there is no report to open.
        Log('Not checked: ' .. seq)
    else
        Log(result['output'])
        os.execute('start "" "' .. result['output'] .. '"')
    end
end
