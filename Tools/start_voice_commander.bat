@echo off
echo Starting ModernCombatRTS Local GPU Voice Commander + AI Radio + Tactical Cortex...
echo  - Ears  : faster-whisper (local CUDA)
echo  - Brain : Qwen3-4B-Instruct (local llama.cpp CUDA)
echo  - Mouth : FasterQwen3TTS 1.7B-VoiceDesign (CUDA-Graph streaming + locked handset DSP)
echo Hold [~], [Mouse4], or [F6] in-game to transmit. [F9] toggles Mission Command AI autonomy.
"%~dp0..\Intermediate\RiverfrontMortarSound\env\Scripts\python.exe" "%~dp0riverfront_voice_commander.py" %*
pause
