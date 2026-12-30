@echo off
echo Starting ModernCombatRTS Local GPU Voice Commander (TITAN RTX / faster-whisper)...
echo Hold [~], [Mouse4], or [F6] in-game to transmit grid orders.
"%~dp0..\Intermediate\RiverfrontMortarSound\env\Scripts\python.exe" "%~dp0riverfront_voice_commander.py" %*
pause
