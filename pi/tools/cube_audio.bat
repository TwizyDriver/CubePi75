@echo off
rem Startet die Tonuebertragung zum Wuerfel (Doppelklick). Einmalig vorher: py -m pip install pyaudiowpatch numpy
cd /d "%~dp0"
py cube_audio.py %*
pause
