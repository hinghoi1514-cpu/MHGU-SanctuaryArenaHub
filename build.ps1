param(
    [string]$ZigExe = 'zig'
)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$bld  = Join-Path $root 'build'
New-Item -ItemType Directory -Force -Path $bld | Out-Null

$cflags = @(
    '-target', 'arm-freestanding-eabi', '-mcpu=cortex_a57', '-mfloat-abi=softfp', '-mfpu=neon', '-marm',
    '-O2', '-fPIC', '-fvisibility=hidden', '-ffreestanding', '-fno-exceptions',
    '-fno-asynchronous-unwind-tables', '-fno-unwind-tables', '-fno-stack-protector',
    '-Wall', '-Wextra', '-I', (Join-Path $root 'src')
)
$ldflags = @(
    'ld.lld', '-m', 'armelf_linux_eabi', '-shared', '--hash-style=sysv',
    '--allow-shlib-undefined', '--build-id=none', '-z', 'max-page-size=0x1000',
    '-Bsymbolic', '-T', (Join-Path $root 'tools\nro.ld')
)

function Compile-Obj($src, $obj) {
    & $ZigExe cc @cflags -c $src -o $obj
    if ($LASTEXITCODE -ne 0) { throw "Compile failed: $src" }
}

Compile-Obj (Join-Path $root 'tools\nro_crt0.S') (Join-Path $bld 'nro_crt0.o')
Compile-Obj (Join-Path $root 'src\plugin_arena_main.c')            (Join-Path $bld 'main.o')
Compile-Obj (Join-Path $root 'src\frontend\arena_frontend.c')              (Join-Path $bld 'frontend.o')
Compile-Obj (Join-Path $root 'src\backend\arena_backend.c')              (Join-Path $bld 'backend.o')

$elf = Join-Path $bld 'sanctuary_arena_hub.elf'
$nro = Join-Path $bld 'sanctuary_arena_hub.nro'
& $ZigExe @ldflags (Join-Path $bld 'nro_crt0.o') (Join-Path $bld 'main.o') (Join-Path $bld 'frontend.o') (Join-Path $bld 'backend.o') -o $elf
if ($LASTEXITCODE -ne 0) { throw "Link failed" }
node (Join-Path $root 'tools\elf2nro.js') $elf $nro
if ($LASTEXITCODE -ne 0) { throw "elf2nro failed" }
Write-Host "[build] Built $nro"