<#
.SYNOPSIS
    Writes App/Src/Scraper/ScreenScraper/ScreenScraperDevCredentials.local.h from your ScreenScraper developer id and password.
.DESCRIPTION
    RetroManager needs its own ScreenScraper developer credentials to talk to the ScreenScraper API, and they must never be committed.
    This script asks for the id and the password (typed hidden, never printed), hides them with a random single-byte XOR so a plain
    scan of the built program does not show them, and writes them as C++ byte arrays into the header named above. Git ignores
    *.local.h, and ScreenScraperDevCredentials.cpp includes the header when it exists. The XOR is obfuscation, not encryption.
.PARAMETER DevId
    Optional. When left out the script asks for it.
.PARAMETER DevPassword
    Optional. When left out the script asks for it. Prefer the prompt: a value on a command line shows in the shell history.
.EXAMPLE
    Tools\MakeDevCredentials.ps1
#>
[CmdletBinding()]
param(
    [string]$DevId,
    [string]$DevPassword
)

$ErrorActionPreference = 'Stop'

function ConvertFrom-SecureText([System.Security.SecureString]$Secure)
{
    $ptr = [System.Runtime.InteropServices.Marshal]::SecureStringToBSTR($Secure)
    try { return [System.Runtime.InteropServices.Marshal]::PtrToStringBSTR($ptr) }
    finally { [System.Runtime.InteropServices.Marshal]::ZeroFreeBSTR($ptr) }
}

function ConvertTo-XorLiteral([byte[]]$Bytes, [byte]$Key)
{
    return (($Bytes | ForEach-Object { '0x{0:x2}' -f ($_ -bxor $Key) }) -join ', ')
}

if (-not $DevId) { $DevId = ConvertFrom-SecureText (Read-Host -Prompt 'ScreenScraper developer id' -AsSecureString) }
if (-not $DevPassword) { $DevPassword = ConvertFrom-SecureText (Read-Host -Prompt 'ScreenScraper developer password' -AsSecureString) }
if (-not $DevId -or -not $DevPassword) { Write-Error 'Both the developer id and the password are needed.'; exit 1 }

$key = [byte](Get-Random -Minimum 1 -Maximum 256)
$idBytes = [System.Text.Encoding]::UTF8.GetBytes($DevId)
$passwordBytes = [System.Text.Encoding]::UTF8.GetBytes($DevPassword)

$target = Join-Path $PSScriptRoot '..\App\Src\Scraper\ScreenScraper\ScreenScraperDevCredentials.local.h'
$text = @"
// Written by Tools/MakeDevCredentials.ps1. Git ignores it (*.local.h): never commit it.
// The developer id and password, hidden from a plain scan of the program file with a single-byte XOR.
#pragma once

#include <cstddef>

inline const unsigned char kDevIdXor[] = { $(ConvertTo-XorLiteral $idBytes $key) };
inline const unsigned char kDevPasswordXor[] = { $(ConvertTo-XorLiteral $passwordBytes $key) };
inline const std::size_t kDevIdXorLen = $($idBytes.Length);
inline const std::size_t kDevPasswordXorLen = $($passwordBytes.Length);
inline const unsigned char kXorKey = 0x$('{0:x2}' -f $key);
"@
[System.IO.File]::WriteAllText([System.IO.Path]::GetFullPath($target), $text.Replace("`r`n", "`n") + "`n", (New-Object System.Text.UTF8Encoding($false)))
Write-Host 'Wrote ScreenScraperDevCredentials.local.h (git ignores it). Rebuild to use it.'
