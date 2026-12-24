@echo off
chcp 65001 >nul
setlocal

set "MYSQL=C:\Program Files\MySQL\MySQL Server 8.0\bin\mysql.exe"
set "SQL=%~dp0后端及数据库\000 - 副本\111这里这里.sql"

if not exist "%MYSQL%" (
    echo MySQL client was not found.
    pause
    exit /b 1
)
if not exist "%SQL%" (
    echo The project SQL file was not found.
    pause
    exit /b 1
)

echo This will create the library demo database and sample records.
echo Enter the MySQL root password when prompted. The password will not appear.
echo.
"%MYSQL%" --no-defaults --default-character-set=utf8mb4 --host=127.0.0.1 --port=3306 --user=root --password < "%SQL%"
set "RESULT=%ERRORLEVEL%"
echo.
if not "%RESULT%"=="0" (
    echo Import failed. Existing data was not overwritten. Please share the error shown above.
    pause
    exit /b %RESULT%
)
echo Import completed. You can now connect in LibraryDesk.
pause
