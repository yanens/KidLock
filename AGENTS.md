# Development rules
Preserve the repository structure. Production implementation belongs in src,
independent diagnostic utilities in tools, tests in tests, documentation in docs,
build outputs and temporary files in out, and release packages in artifacts.
Keep one canonical implementation for each responsibility. Use Git history;
never create backup, version-suffixed, old.cpp, fixed.cpp, or final.cpp source copies.
Remove obsolete implementations after verified replacement.
Do not commit generated binaries, IDE caches, temporary logs, machine-specific
absolute paths, secrets, or raw keyboard input records.
Update README.md, docs/ARCHITECTURE.md, docs/DECISIONS.md,
docs/ACCEPTANCE.md, and CHANGELOG.md instead of adding patch reports.
Use English for source, comments, documentation, scripts, and commit messages.
Use C++20, Unicode Win32, MSVC, CMake, RAII, and minimal dependencies.
Do not modify or copy the previous KidLock repository.
The project is in maintenance after 1.3.0: fix defects and compatibility issues,
do not add features or milestones. Any change to suppression, emergency
recovery, deadlines, activation or the acceptance gate raises safetyRevision
and must be documented in docs/SAFETY.md and docs/DECISIONS.md. Never write
acceptance records on the user's behalf. Never arm real hooks in default
automated tests.
Physical experiments require explicit approval and actual user observations.
Never claim automated verification proves physical interception.