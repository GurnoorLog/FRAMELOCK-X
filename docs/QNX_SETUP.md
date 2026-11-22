# QNX 8.0 x86-64 on Windows 11

## SDK and cross-build

Use QNX Software Center on the Windows host. With your existing entitlement, install the current stable QNX SDP 8.0 packages offered to you, including Windows x86-64 host compiler and binary tools, x86-64 QNX target headers and runtime, and the VM image generator and runtime packages for the virtual target. Keep the SDK, downloaded packages and VM directory outside the project. The installed package versions found during Prompt 0 are in [STATUS](STATUS.md). [QNX host installation](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.qnxsdp.quickstart/topic/install_host.html)

Locate `qnxsdp-env.bat` at the base of the installation shown in Software Center. From the repository root, run the following with the real directory. The example uses this workstation's detected layout.

```powershell
.\tools\build-qnx.cmd "$env:USERPROFILE\qnx800"
$LASTEXITCODE
```

The script initializes the vendor environment in the same command process as the compiler, reports `QNX_HOST` and `QNX_TARGET`, lists variants, compiles with `-Vgcc_ntox86_64 -std=c11` and checks ELF class, machine and QNX runtime interpreter. An exit code of 0 identifies a successful current run. Retrieve `build\qnx\framelock_hello` and `build\qnx\readelf.txt`. [QNX command-line setup](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.prog/topic/devel_OS_version.html), [qcc](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.utilities/topic/q/qcc.html), [readelf](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.utilities/topic/r/readelf.html)

## Generate the guest

QNX lists VirtualBox and VMware as Windows x86-64 VM platforms. It lists QEMU on Ubuntu for `mkqnximage`. The separately downloadable QEMU Quick Start package `com.qnx.qnx800.quickstart.qemu` ships a shell-based unpack procedure and is unnecessary for the Windows-generated guest. The QNX Toolkit quickstart illustrates the VMware route if that hypervisor is available. [VM platform support](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.utilities/topic/m/mkqnximage.html), [QEMU Quick Start package](https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti_qemu/getting_started.html), [QNX Toolkit VMware target](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.qnxsdp.quickstart/topic/create_target_system.html)

In VirtualBox, verify a host-only network exists and has DHCP enabled. `VBoxManage list hostonlyifs` lists the interface. `VBoxManage list dhcpservers` checks the DHCP service. If the network is missing, the QNX VM generator documentation describes creating it from VirtualBox Tools → Network. Use the normal Windows account that owns the VirtualBox configuration.

Run these commands in **Command Prompt**. Substitute observed installation paths and choose a new directory for a new guest. On later runs, use the existing directory to reuse that guest.

```bat
set "PATH=C:\Program Files\Oracle\VirtualBox;%PATH%"
call "%USERPROFILE%\qnx800\qnxsdp-env.bat"
mkdir "%LOCALAPPDATA%\FRAMELOCK-X\qnx8-vbox"
cd /d "%LOCALAPPDATA%\FRAMELOCK-X\qnx8-vbox"
mkqnximage --type=vbox --arch=x86_64 --hostname=framelock-qnx8 --build
mkqnximage --run
mkqnximage --getip
```

Inspect `output\vbox-create.log` and `VBoxManage showvminfo framelock-qnx8` if the generator reports VirtualBox errors. A generated disk, registered VM or generator exit code of 0 alone does not establish a bootable guest. Check that a disk is attached and verify the boot in the console before transferring the binary. On the VMware path use the QNX Toolkit flow above or `mkqnximage --type=vmware --arch=x86_64` per the generator reference.

### Recovery for the VM generated on this workstation

VirtualBox rejected the generated VMDK path and a VDI in the same output directory with `VERR_PATH_NOT_FOUND`. Converting the raw disk and placing the VDI in the standard VirtualBox folder allowed disk attachment. The host-only network then failed with `VERR_INTNET_FLT_IF_NOT_FOUND`; per-VM NAT allowed startup with SSH forwarding bound to the host loopback interface. These commands reproduce those recovery steps on a fresh generated VM with no disk attached and a free TCP port 22280.

```bat
VBoxManage convertfromraw "%CD%\output\disk-vbox" "%USERPROFILE%\VirtualBox VMs\framelock-qnx8-bootstrap.vdi" --format VDI
VBoxManage storageattach framelock-qnx8 --storagectl IDE --port 0 --device 0 --type hdd --medium "%USERPROFILE%\VirtualBox VMs\framelock-qnx8-bootstrap.vdi"
VBoxManage modifyvm framelock-qnx8 --nic1 nat --natpf1 "framelock-ssh,tcp,127.0.0.1,22280,,22"
VBoxManage startvm framelock-qnx8 --type headless
```

The retained VM already has these settings. With VirtualBox 7.1.10, it stalled at the boot loader while the Windows hypervisor backend masked guest XSAVE and AVX. It booted under VirtualBox 7.2.22 with those features exposed. To start the retained guest after shutdown, run `VBoxManage startvm framelock-qnx8 --type headless`, then wait for the console to report `Startup complete`. [Guest evidence](../evidence/qnx-guest-attempt.txt), [Oracle NAT port forwarding](https://docs.oracle.com/en/virtualization/virtualbox/7.1/user/networkingdetails.html), [Oracle 7.2 changelog](https://docs.oracle.com/en/virtualization/virtualbox/7.2/relnotes/ChangeLog.html)

## Transfer and run

For the retained guest, use `127.0.0.1:22280` from the Windows host. The tested QNX OpenSSH instance offered AES-CTR ciphers and keyboard-interactive authentication. The Windows client's default negotiation failed with a MAC error. These PowerShell commands use the working transport options. For a separately generated VM with direct networking, use its detected isolated IP and the applicable SSH port. Confirm the host key identifies the intended guest when connecting for the first time. [QNX virtual machine connection and transfer](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.utilities/topic/m/mkqnximage.html)

```powershell
New-Item -ItemType Directory -Force build/recovery | Out-Null
$transport = @(
    '-o', 'UserKnownHostsFile=build/recovery/qnx-known-hosts',
    '-o', 'IdentityFile=none',
    '-o', 'PubkeyAuthentication=no',
    '-o', 'PreferredAuthentications=keyboard-interactive',
    '-c', 'aes128-ctr', '-o', 'MACs=hmac-sha2-256'
)
$guest = 'qnxuser@127.0.0.1'
ssh @transport -p 22280 $guest 'uname -a; uname -m; ifconfig vtnet0'
scp @transport -P 22280 .\build\qnx\framelock_hello "${guest}:framelock_hello"
"scp_exit=$LASTEXITCODE"
Get-FileHash -Algorithm SHA256 .\build\qnx\framelock_hello
ssh @transport -p 22280 $guest 'openssl dgst -sha256 "$HOME/framelock_hello"'
```

After confirming SCP exit 0 and matching digests, run the guest program and capture both output streams.

```powershell
$remote = @'
set -e
file="$HOME/framelock_hello"
chmod u+x "$file"
capture=$(mktemp -d)
rc=0
"$file" >"$capture/stdout" 2>"$capture/stderr" || rc=$?
printf 'guest_stdout:\n'
cat "$capture/stdout"
printf 'guest_stderr:\n'
cat "$capture/stderr"
printf 'guest_stderr_bytes='
wc -c <"$capture/stderr"
printf 'guest_exit=%s\n' "$rc"
exit "$rc"
'@
ssh @transport -p 22280 $guest ($remote.Replace([string][char]13,''))
"ssh_exit=$LASTEXITCODE"
```

The verified guest reported QNX 8.0.0 and `x86_64` in `uname -a`. Require QNX with release in the 8.0 line and x86-64 architecture, the exact output below, empty stderr, and both exit codes zero. Record the host-side SHA-256 alongside the commands and guest transcript.

```text
FRAMELOCK-X: QNX Neutrino x86-64 smoke test
```

## Reproduce the native IPC tests

Use the retained VirtualBox guest, a pinned SSH host key for that guest in the file above, and PowerShell 7. Supply the guest account explicitly. The script checks QNX identity before transfer, uploads four IPC programs, two prior regression artifacts and a shell harness to a fresh private directory, and checks each Windows/guest SHA-256 before running. It prompts for the guest login through SSH and does not store it. It stops only the processes launched by that test and leaves the VM running. Build the prior test executables first if missing.

```powershell
.\tools\build-qnx.cmd "$env:USERPROFILE\qnx800"
.\tools\build-qnx-verifier.cmd "$env:USERPROFILE\qnx800"
.\tools\build-qnx-ipc.cmd "$env:USERPROFILE\qnx800"
.\tools\deploy-qnx-ipc.ps1 -Guest '<guest-user>@127.0.0.1'
python tests/check_qnx_e2e.py build/prompt2-qnx/guest.txt --jsonl build/prompt2-qnx/e2e.jsonl
```

For a guest-side rerun from a fresh verified deployment directory, use `sh ./qnx-e2e.sh`. Its child directories, `repeat-a` and `repeat-b`, must be new. Keep those directories and their logs for evidence. The harness prints all commands, `pidin` output, protocol decisions, pose events, and exit markers into the transcript. Numeric matrix checks run on the Windows host against that guest output.
