# Install the build and packaging dependencies on Windows.
# Run from an elevated PowerShell prompt.
$ErrorActionPreference = "Stop"

if (-not (Get-Command choco -ErrorAction SilentlyContinue)) {
    Write-Error "Chocolatey is required: https://chocolatey.org/install"
}

choco install -y cmake ninja nsis git
Write-Host "Windows build dependencies installed."
