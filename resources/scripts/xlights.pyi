"""Type stub for the module xLights provides to Python scripts (Tools > Run Script).

Copy this file next to your scripts so your editor can autocomplete the API.
The module only exists inside xLights; it cannot be imported from a normal Python.
"""

from typing import Any, Iterable, Mapping

ShowFolder: str
UserScriptsFolder: str
SystemScriptsFolder: str

def RunCommand(cmd: str, params: Mapping[str, Any] | None = None, **kwargs: Any) -> Any:
    """Run an xLights automation command (see "xlDo Commands.txt").

    Parameters can be passed as a dict, as keyword arguments, or both.
    Returns the decoded JSON response (usually a dict with "res" and "msg"),
    or the raw text if the response is not JSON.
    """

def Log(*values: Any) -> None:
    """Write a line to the script log. print() also goes to the log."""

def ShowMessage(text: str) -> None: ...
def PromptString(message: str) -> str: ...
def PromptOption(question: str, title: str = "Question", button1: str = "Yes", button2: str = "No") -> str:
    """Return the label of the button pressed."""

def PromptDirectory(message: str, default_path: str = "") -> str:
    """Return the chosen folder, or "" if cancelled."""

def PromptSelection(items: Iterable[str], message: str) -> str:
    """Return the chosen item, or "" if cancelled."""

def PromptMultiSelection(items: Iterable[str], message: str) -> list[str]:
    """Return the checked items (all start checked)."""

def PromptSequences() -> tuple[list[str], bool]:
    """Return (sequence_paths, force_high_definition) from the batch-render picker."""
