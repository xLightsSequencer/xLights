### Lua Scripting API
The Script Runner Dialog allows the user to run [Lua](http://www.lua.org/manual/5.3/manual.html) Scripts to control xLights functions.

#### Lua Types
  - boolean true
  - string 'Sample'
  - number 1
  - table {a="Test", b=2}
  - function a=Print()

#### xLights Specific

##### Variables
  - "showfolder", string, Current Show Folder
  - "userscriptsfolder", string, Scripts Folder in Show Folder
  - "systemscriptsfolder", string, Scripts Folder in xLights Install Directory
  - "userscripsfolder" and "systemscripsfolder", the old misspelled names of the two above

Both folders end with a path separator. `require` looks for modules in the show folder's scripts first, then in the xLights ones.

##### Functions

| Name             | Input Parameters Types           | Return Types | Description                                 |
| ---------------- | -------------------------------- | ------------ | ------------------------------------------- |
| RunCommand       | string command, table parameters | table        | Calls xlDo Automation Command; values may be strings, numbers or true/false |
| PromptSequences  |                                  | table        | Opens GUI to Select Sequence Files          |
| ShowMessage      | string message                   |              | Opens MessageBox with message               |
| PromptString     | string message                   | table        | Opens Text Entry Dialog for User Entry      |
| PromptDirectory  | string message, string defaultPath | string     | Opens Directory Browser Dialog for User Entry |
| PromptSelection  | table item, string message       | string       | Opens Item Selection Dialog                 |
| PromptMultiSelection | table item, string message    | table        | Opens Multi Item Selection Dialog (right-click for Select All/None/Highlighted) |
| SplitString      | string text, string delimiter    | table        | Splits single string into table of strings  |
| JoinString       | table items, string delimiter    | string       | Joins table of strings into single string   |
| JSONToTable      | string json                      | table        | Create Table of JSON Parameters Recursively |
| TableToJSON      | table items                      | string       | Create JSON of Table Parameters Recursively |
| Log              | string/number/boolean value      |              | Log Message to Script Dialog                |
