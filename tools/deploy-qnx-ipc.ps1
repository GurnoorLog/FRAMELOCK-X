param(
    [Parameter(Mandatory)][ValidatePattern('^[A-Za-z0-9_.-]+@[A-Za-z0-9_.-]+$')][string]$Guest,
    [ValidateRange(1,65535)][int]$Port = 22280,
    [string]$KnownHosts = 'build/recovery/qnx-known-hosts',
    [string]$Transcript = 'build/prompt2-qnx/guest.txt',
    [ValidateSet('prompt2-qnx','prompt3-qnx','prompt3-race')][string]$Build = 'prompt2-qnx',
    [string]$ArtifactDirectory,
    [string]$IdentityFile
)

$ErrorActionPreference = 'Stop'
$transport = @(
    '-o', 'ConnectTimeout=10', '-o', 'StrictHostKeyChecking=yes',
    '-o', "UserKnownHostsFile=$KnownHosts",
    '-c', 'aes128-ctr', '-o', 'MACs=hmac-sha2-256'
)
$transport += if ($IdentityFile) {
    @('-i', (Resolve-Path -LiteralPath $IdentityFile).Path, '-o', 'IdentitiesOnly=yes',
      '-o', 'BatchMode=yes', '-o', 'PreferredAuthentications=publickey')
} else {
    @('-o', 'IdentityFile=none', '-o', 'PubkeyAuthentication=no',
      '-o', 'PreferredAuthentications=keyboard-interactive')
}
$directory = if ($ArtifactDirectory) { $ArtifactDirectory } else { "build/$Build" }
$directory = (Resolve-Path -LiteralPath $directory).Path
$artifacts = [ordered]@{
    framelock_safety = "$directory/framelock_safety"
    framelock_sensor_sim = "$directory/framelock_sensor_sim"
    framelock_motion_sim = "$directory/framelock_motion_sim"
    framelock_ctl = "$directory/framelock_ctl"
    verifier_tests = 'build/prompt1-qnx/verifier_tests'
    framelock_hello = 'build/qnx/framelock_hello'
    'qnx-e2e.sh' = "$directory/qnx-e2e.sh"
}
if ($ArtifactDirectory) {
    $artifacts.verifier_tests = "$directory/verifier_tests"
    $artifacts.framelock_hello = "$directory/framelock_hello"
}
$harness = if ($Build -eq 'prompt3-race') { 'tests/qnx-races.sh' } else { 'tests/qnx-e2e.sh' }
$source = [IO.File]::ReadAllText((Resolve-Path $harness).Path)
[IO.File]::WriteAllText($artifacts['qnx-e2e.sh'], $source.Replace("`r`n", "`n"))
$expected = @{}
foreach ($name in $artifacts.Keys) {
    $expected[$name] = (Get-FileHash -Algorithm SHA256 -LiteralPath $artifacts[$name]).Hash.ToLowerInvariant()
}

$setup = 'set -e; uname -a; case "$(uname -s)" in QNX) ;; *) exit 2;; esac; case "$(uname -a)" in *" 8.0."*" x86_64") ;; *) exit 2;; esac; umask 077; mktemp -d "$HOME/framelock-ipc.XXXXXXXX"'
Write-Host 'SSH identity check and private deployment directory'
$identity = @(ssh @transport -p $Port $Guest $setup)
$identityExit = $LASTEXITCODE
if ($identityExit -ne 0) {
    throw "SSH identity check failed with exit $identityExit before upload"
}
if ($identity.Count -ne 2 -or
    $identity[0] -notmatch '^QNX .+ 8\.0\.\d+ .+ x86_64$' -or
    $identity[1] -notmatch '^/[A-Za-z0-9_./-]+/framelock-ipc\.[A-Za-z0-9]+$') {
    throw 'The endpoint did not return a verified QNX 8.0 x86-64 identity and private run directory'
}
$remote = $identity[1]
Write-Host $identity[0]
Write-Host 'SCP four IPC executables, two regression executables, and the guest harness'
$upload = @($artifacts.Values)
scp @transport -P $Port @upload "${Guest}:${remote}/"
if ($LASTEXITCODE -ne 0) { throw "SCP failed with exit $LASTEXITCODE" }

$prologue = "set -e; cd '$remote'; "
foreach ($name in $artifacts.Keys) {
    $prologue += ('digest=$(openssl dgst -sha256 ''{0}''); case "$digest" in *{1}) printf "%s\n" "$digest";; *) exit 2;; esac; ' -f $name, $expected[$name])
}
$prologue += 'chmod u+x framelock_safety framelock_sensor_sim framelock_motion_sim framelock_ctl verifier_tests framelock_hello; rc=0; sh ./qnx-e2e.sh > harness.txt 2>&1 || rc=$?; cat harness.txt; exit "$rc"'
$identity[0], 'identity_exit=0', 'scp_exit=0', 'Guest SHA-256 checks precede execution', '$ sh ./qnx-e2e.sh' |
    Set-Content -LiteralPath $Transcript -Encoding utf8
ssh @transport -p $Port $Guest $prologue 2>&1 | Tee-Object -FilePath $Transcript -Append
$status = $LASTEXITCODE
"ssh_exit=$status" | Add-Content -LiteralPath $Transcript -Encoding utf8
exit $status
