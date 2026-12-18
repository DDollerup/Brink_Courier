# Working across computers

The shared game source and packed runtime assets live on [GitHub](https://github.com/DDollerup/Brink_Courier). The ChatGPT project holds discussions and instructions. Each computer has its own files, tools and saves. A thread can still be running on the computer where it started.

## First checkout

On a new Linux computer or in a cloud workspace without a checkout, run

```sh
git clone --depth 1 --no-single-branch https://github.com/DDollerup/Brink_Courier.git
cd Brink_Courier
```

If the workspace already contains the repository, open it and check `git status -sb` and `git remote -v`. Read [AGENTS.md](../AGENTS.md) and the latest [work log](../WORK_LOG.md) entries. Older absolute links in the log refer to local evidence on the original machine. The packed game runs without the original audio masters.

## Desktop tests

On Ubuntu with package installation available, run

```sh
sudo apt-get update
sudo apt-get install -y build-essential cmake ninja-build libsdl2-dev ffmpeg
sh tools/test_desktop.sh
```

The same command runs in GitHub Actions on main and on pull requests. It uses a separate build directory and includes the opening movie test. See the [README](../README.md) for interactive play and Vita builds.

## Switching machines

- Start from a clean checkout. Use `git switch main`, then `git pull --ff-only origin main`. For parallel tasks, create a separate branch per task with `git switch -c codex/my-task`.
- Before switching machines, record the test result and pending work in WORK_LOG.md. Review the diff, commit the intended files and push the branch with `git push -u origin HEAD` when authorized. Never put credentials, personal saves or hardware dumps in this public repository.
- To resume a branch on a shallow clone, run `git fetch origin refs/heads/codex/my-task:refs/remotes/origin/codex/my-task` and `git switch -c codex/my-task --track origin/codex/my-task` for the first checkout of that branch. Use the actual branch name throughout.
- Keep editable Solid Craft files and their exports together. Keep local controller sessions, Vita deployment and physical audio or frame-rate checks on a connected computer. Report desktop, cloud and hardware results separately.
