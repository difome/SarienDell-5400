$ErrorActionPreference='Stop'
New-Item -ItemType Directory -Force build/lid |Out-Null
./build/tool/ziglang/zig.exe cc -std=c11 -Wall -Wextra -Werror lid/test.c -o build/lid/test.exe
if ($LASTEXITCODE){throw 'compile'}
./build/lid/test.exe
if ($LASTEXITCODE){throw 'test'}
