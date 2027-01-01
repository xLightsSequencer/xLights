#ifndef GITUTILS_H
#define GITUTILS_H

#include <string>
#include <vector>
#include <functional>

struct GitUtils
{
	// Instance() is a convenience default usable when only one folder needs
	// tracking at a time. The constructor is public so callers that need to
	// track two folders at once (e.g. a status query against the show folder
	// while a backup commit runs against a separate backup folder) can just
	// construct their own GitUtils rather than fight over the singleton's
	// single m_folder.
	GitUtils();

	static GitUtils& Instance();

	[[nodiscard]] bool IsGitInstalled() const;

	void SetFolder(std::string folder);

	[[nodiscard]] bool IsFolderInGit() const;

	[[nodiscard]] std::string GetLocalBranch() const;

	[[nodiscard]] std::string GetRemoteBranch() const;

	[[nodiscard]] std::string GetLocalHash() const;

	[[nodiscard]] std::string CalcShortHash() const;

	[[nodiscard]] bool HasLocalChanges() const;

	bool StashChanges() const;

	bool UnStashChanges() const;

	bool AddFile(std::string const& filePath);

	// Initializes a git repo in the current folder if it isn't one already.
	// Returns true if the folder is (now) a git repo.
	bool InitRepo();

	// Commits whatever is currently staged (via AddFile - this does NOT
	// stage anything itself). Returns false if nothing was staged or the
	// commit failed.
	bool CommitAll(std::string const& message) const;

	// Push/pull the current branch against its configured remote. Returns
	// false (with details in outOutput) if there's no remote configured or
	// the command's output looks like an error.
	bool Push(std::string& outOutput) const;
	bool Pull(std::string& outOutput) const;

private:
	bool findGitInstallLocation() const;

	bool checkIfFolderIsInGit();

	std::string RunGitCommand(std::string const& cmd) const;
	std::string RunGitCommandInFolder(std::string const& cmd) const;

	bool m_hasGit{ false };
	bool m_folderInGit{ false };
	std::string m_folder;
	std::string m_localBranch;
	std::string m_remoteBranch;
	std::string m_hash;
};

#endif
