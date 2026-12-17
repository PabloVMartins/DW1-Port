@echo off
rem Grava os controles e o log para enviar na conversa quando algo der errado.
cd /d "%~dp0"
if exist cartao1.mcd copy /y cartao1.mcd cartao1_inicio.mcd >nul
DigimonWorld.exe --gravar controles.txt --debug > log.txt 2>&1
echo.
echo Gravacao terminada. Envie controles.txt, log.txt e cartao1_inicio.mcd
echo (estao na pasta do jogo, que vai abrir agora).
start "" "%~dp0"
pause
