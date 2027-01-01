#include "GitUtils.h"

#include <cstdio>
#include <array>
#include <regex>
#include <spdlog/fmt/fmt.h>

#ifdef _WIN32
#define popen _popen
#define pclose _pclose
#endif

#include <log.h>

GitUtils& GitUtils::Instance()
{
	static GitUtils git;
	return git;
}

GitUtils::GitUtils()
{
	//look for Git installed
	//maybe a factory for Win/OSX/Linux
	if (findGitInstallLocation()) {
		m_hasGit = true;
	}
}

bool GitUtils::IsGitInstalled() const
{
	return m_hasGit;
}

bool GitUtils::IsFolderInGit() const
{
	return m_folderInGit;
}

std::string GitUtils::GetLocalBranch() const
{
	return m_localBranch;
}

std::string GitUtils::GetRemoteBranch() const
{
	return m_remoteBranch;
}

std::string GitUtils::GetLocalHash() const
{
	if (!m_folderInGit) {
		return {};
	}
	return m_hash;
}

void GitUtils::SetFolder(std::string folder)
{
	m_folder = std::move(folder);
	if (!m_hasGit) {
		m_folderInGit = false;
		return;
	}
	m_localBranch.clear();
	m_remoteBranch.clear();
	m_folderInGit = checkIfFolderIsInGit();
	m_hash = CalcShortHash();
}

bool GitUtils::HasLocalChanges() const
{
	if (!m_folderInGit) {
		return false;
	}

	std::string output = RunGitCommandInFolder("git status --short --untracked-files=no");
	if (!output.empty()) {
		return true;
	}
	return false;
}

bool GitUtils::StashChanges() const
{
	if (!m_folderInGit) {
		return false;
	}

	std::string output = RunGitCommandInFolder("git stash");
	// popen doesn't give us the exit code easily via output alone,
	// but a non-empty output from git stash typically means success
	return !output.empty();
}

bool GitUtils::UnStashChanges() const
{
	if (!m_folderInGit) {
		return false;
	}

	std::string output = RunGitCommandInFolder("git stash apply");
	return !output.empty();
}

std::string GitUtils::CalcShortHash() const
{
	if (!m_folderInGit) {
		return {};
	}

	std::string output = RunGitCommandInFolder("git rev-parse --short=7 HEAD");
	// Trim trailing newline
	while (!output.empty() && (output.back() == '\n' || output.back() == '\r')) {
		output.pop_back();
	}
	return output;
}

bool GitUtils::AddFile(std::string const& filePath)
{
	if (!m_folderInGit) {
		return false;
	}

	// Always re-run "git add" - it's idempotent, and a file that was staged
	// in a previous commit still needs re-staging here if it changed since
	// (a one-time "don't re-add" cache would silently skip restaging a
	// changed file on a later commit).
	RunGitCommandInFolder(fmt::format("git add \"{}\"", filePath));
	// git add produces no output on success
	return true;
}

bool GitUtils::InitRepo()
{
	if (!m_hasGit) {
		return false;
	}
	if (m_folderInGit) {
		return true;
	}

	RunGitCommandInFolder("git init");
	m_folderInGit = checkIfFolderIsInGit();
	if (m_folderInGit) {
		m_hash = CalcShortHash();
	}
	return m_folderInGit;
}

bool GitUtils::CommitAll(std::string const& message) const
{
	if (!m_folderInGit) {
		return false;
	}

	// Does NOT stage anything itself (no "git add -A") - callers decide what
	// gets staged first (e.g. xLightsFrame::OnGitCommit stages only files
	// under its 100MB limit via AddFile()). This just commits whatever is
	// already staged.
	std::string staged = RunGitCommandInFolder("git status --short");
	if (staged.empty()) {
		return false;
	}

	std::string escaped = message;
	for (auto& c : escaped) {
		if (c == '"') c = '\'';
	}
	std::string cmd = fmt::format(
		"git -c user.name=\"xLights\" -c user.email=\"xlights@noreply.local\" commit -m \"{}\"", escaped);
	std::string output = RunGitCommandInFolder(cmd);
	return output.find("nothing to commit") == std::string::npos;
}

bool GitUtils::Push(std::string& outOutput) const
{
	outOutput.clear();
	if (!m_folderInGit) {
		outOutput = "Not a git repository.";
		return false;
	}

	// git writes its normal progress/result text to stderr, not stdout -
	// redirect so RunGitCommand (which only captures stdout) actually sees it.
	outOutput = RunGitCommandInFolder("git push 2>&1");

	if (outOutput.find("fatal:") != std::string::npos ||
		outOutput.find("error:") != std::string::npos ||
		outOutput.find("rejected") != std::string::npos) {
		return false;
	}
	return true;
}

bool GitUtils::Pull(std::string& outOutput) const
{
	outOutput.clear();
	if (!m_folderInGit) {
		outOutput = "Not a git repository.";
		return false;
	}

	outOutput = RunGitCommandInFolder("git pull 2>&1");

	if (outOutput.find("fatal:") != std::string::npos ||
		outOutput.find("error:") != std::string::npos ||
		outOutput.find("CONFLICT") != std::string::npos) {
		return false;
	}
	return true;
}

bool GitUtils::findGitInstallLocation() const
{
	std::string output = RunGitCommand("git --version");

	static const std::regex ver_regex("version [0-9]+\\.[0-9]+\\.[0-9]+");
	if (std::regex_search(output, ver_regex)) {
		return true;
	}

	if (!output.empty()) {
		spdlog::debug("Error: {}.", output);
	}

	return false;
}

bool GitUtils::checkIfFolderIsInGit()
{
	std::string output = RunGitCommandInFolder("git status --short --branch --untracked-files=no");

	if (output.empty()) {
		return false;
	}

	// Get the first line
	std::string firstLine = output.substr(0, output.find('\n'));

	// Remove "## " prefix
	if (firstLine.size() > 3 && firstLine.substr(0, 3) == "## ") {
		firstLine = firstLine.substr(3);
	}

	// Replace "..." with "="
	std::string::size_type pos = firstLine.find("...");
	if (pos != std::string::npos) {
		firstLine.replace(pos, 3, "=");
	}

	// Split on '='
	std::string::size_type eqPos = firstLine.find('=');
	if (eqPos != std::string::npos) {
		m_localBranch = firstLine.substr(0, eqPos);
		m_remoteBranch = firstLine.substr(eqPos + 1);
	} else {
		m_localBranch = firstLine;
	}

	return true;
}

std::string GitUtils::RunGitCommand(std::string const& cmd) const
{
	std::array<char, 256> buffer;
	std::string result;
	FILE* pipe = popen(cmd.c_str(), "r");
	if (!pipe) {
		return {};
	}
	while (fgets(buffer.data(), buffer.size(), pipe)) {
		result += buffer.data();
	}
	pclose(pipe);
	return result;
}

std::string GitUtils::RunGitCommandInFolder(std::string const& cmd) const
{
	std::string fullCmd = fmt::format("cd \"{}\" && {}", m_folder, cmd);
	return RunGitCommand(fullCmd);
}
