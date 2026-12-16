@echo off
setlocal
pushd "%~dp0" || exit /b 1
set "CHECK=local\smoke-%RANDOM%-%RANDOM%"
mkdir "%CHECK%" || goto error
NativeChecks.exe "route.txt" "%CHECK%\simulation" || goto error
start "" /wait "ClockFixture.exe" --replay "route.txt" "%CHECK%\before" || goto error
start "" /wait "Switchyard.exe" --replay "route.txt" "%CHECK%\after" || goto error
EvidenceChecks.exe "%CHECK%" || goto error
IndexChecks.exe "source" "%CHECK%\index" || goto error
MissionChecks.exe || goto error
ViewportChecks.exe "examples" || goto error
NavigationChecks.exe || goto error
for %%S in (protection capacity loop stops construction surveys delivery experiments) do DirectorChecks.exe %%S "%CHECK%" || goto error
for %%S in (picking grouping spaces gestures) do VisualChecks.exe %%S || goto error
for %%S in (hierarchy validation persistence animation) do SceneChecks.exe %%S "examples" || goto error
for %%S in (move errors policy decision create quality) do ContinuityChecks.exe %%S temp || goto error
HudProbe.exe "%CHECK%\capture" || goto error
QualityChecks.exe protocol || goto error
QualityChecks.exe regression "%CHECK%\capture\frames.txt" || goto error
QualityChecks.exe tamper "%CHECK%\capture\frames.txt" || goto error
echo PASS - reference reproduced and corrected run passed. Evidence in %CHECK%
popd
pause
exit /b 0
:error
echo FAILED - keep this output and the contents of %CHECK%
popd
pause
exit /b 1
