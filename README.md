# SSH Servers for DeepSeek Harness

A DeepSeek Harness plugin for managing remote Linux servers over SSH. From the DSH Desktop sidebar, transfer files with SFTP, resume tmux sessions and check system health. Start a chat in a remote project directory or manage several Linux hosts in one conversation.

**[Watch the 60-second demo (Chinese)](https://laivikto.github.io/dsh-ssh-servers/)** · [中文说明](https://github.com/Laivikto/dsh-ssh-servers/blob/main/README.zh.md)

The demo uses the 2.4.0 interface and sample data. In 2.6.0, individual uploads and downloads support up to 256 MiB per file. The 8 MiB limit still applies to directory TAR archives.

## What's new in 2.6.1

Fixes a Windows timeout that could occur even after SSH diagnostics passed. The plugin now prefers CMD to launch OpenSSH and waits up to three seconds for the local prompt before sending the connection command. PowerShell remains available as a fallback.

## What's new in 2.6.0

- Regular uploads and downloads now allow 256 MiB per file. TAR archives remain capped at 8 MiB. Downloads stage verified 1 MiB parts on disk. Uploads above 8 MiB require remote SHA-256 verification before commit. Older backends retain their original limits.
- A queue of 20 pending downloads reports duplicates, oversized files and overflow. Rate changes apply to the next part or next upload. Failed disk transfers retain partial data for 10 minutes within the session.
- Batch operations show progress, stop after the current item and retry individual failures. Check the destination before retrying an uncertain operation.
- Storage includes a staging diagnostic and clears listing, search and system caches together. Per-host history keeps 20 changes and imports the five legacy backups on save.

<details>
<summary>Earlier releases (2.5.0 and 2.4.0)</summary>

### 2.5.0

- Review one host from the last five backups before saving. Check the target, authentication and private key path.
- Customize host search shortcuts in workspace tools. View options collapse below 330 px.
- CPU alerts use consecutive samples. Expired listings and system information are evicted automatically.
- Copy selected items without overwriting existing destinations. Keep both checks a new upload name before confirmation.
- Per-host transfer presets limit individual SFTP uploads and chunked regular downloads to 512, 1024 or 2048 KiB/s. Pausing preserves completed chunks. Active uploads and whole downloads finish before pausing.

### 2.4.0 workspace

Use Ctrl+Shift+F to search hosts, loaded files, favorite and recent paths, and saved commands. Privacy mode masks the plugin panel only. Right-click a file or choose the ellipsis for actions. Select up to 20 items. Moves stay on one filesystem and never overwrite an existing destination. Trash and text backups remain on the host as hidden files. Recovery indexes are local to the desktop profile. Restore a version to the editor and review the diff before saving.

Scheduled reports require an open panel and a live connection. The latest 48 reports are kept locally. Docker queries require access to Docker on the remote host.

Edit `src/*.inc` and run `npm run build` to regenerate the single-file frontend before running `npm run check` and `npm test`.

[简体中文](https://github.com/Laivikto/dsh-ssh-servers/blob/main/README.zh.md) · [npm](https://www.npmjs.com/package/@laivikto/dsh-ssh-servers) · [Releases](https://github.com/Laivikto/dsh-ssh-servers/releases) · [Report an issue](https://github.com/Laivikto/dsh-ssh-servers/issues)

### Connection checks and monitoring in 2.4.0

- **Connection checks** show DNS, handshake, host key and authentication results in **Manage host**. Copy a redacted report when troubleshooting.
- **Files and transfers** let you reopen recent files, find matching lines in previews, pause and resume queues, and retry failed transfers together.
- **Health alerts** flag disk and memory thresholds or inactive services. Capture a snapshot or enable resource tracking to update the alerts.
- **Jump hosts and projects** support one named OpenSSH jump host and shortcuts to the five most recent projects on each host card.

The inspection prompt now defaults to manual copying. Enable automatic copying in **Backup and restore** if you prefer the previous behavior.

</details>

## Common tasks

| Task | Where to start |
| --- | --- |
| Bring existing SSH hosts into DSH | Open **Backup and restore → Import from ~/.ssh/config**, review the preview, and import the selected hosts. |
| Work on a remote project from chat | Connect with a private key, open **Remote files**, enter the project directory, and choose **Start chat in this directory**. |
| Resume a running terminal job | Open **Manage host → Open or resume tmux terminal** on a server with tmux installed. |

## Install and connect

In DSH Desktop, open **Plugins → Add plugin** (under **Settings** in some versions) and enter `@laivikto/dsh-ssh-servers`. Restart DSH after installing. If you prefer the DSH CLI, run:

```bash
dsh plugin add @laivikto/dsh-ssh-servers
```

For a named profile, add `--profile desktop` before `plugin`, replacing `desktop` with the profile name. To upgrade, use the plugin manager or run `dsh plugin update`, then restart DSH. The sidebar footer shows the versions loaded by the UI and backend.

The package declares DSH `0.2.2-rc.1` or later and Node.js `22.13.0` or later. Use system OpenSSH 7.6 or later. On Windows and macOS, the DSH Desktop file picker helps locate a private key.

1. Click the **SSH** icon in the chat toolbar and add a host. Enter its address, port and username, then choose a local private key or password authentication.
2. Choose a host-key policy and connect. The host card shows the connection state and offers a button to copy the inspection prompt. Automatic copying can be enabled in the backup and restore section.
3. Choose **Open new chat** when you are ready. To resume an existing chat, return to it first and choose **Reconnect in this chat**.

## Working with servers

### Import an OpenSSH configuration

The importer reads the current user's `~/.ssh/config` (on Windows, `%USERPROFILE%\.ssh\config`). It recognizes named `Host` aliases, matching wildcard defaults, `HostName`, `Port`, `User` and one `IdentityFile`. `ProxyJump` can reference one named host from the same file. Jump hosts use public-key authentication. Add passphrase-protected jump host keys to `ssh-agent` first. The preview flags inline destinations, multiple hops, `ProxyCommand`, and `Include`. Add configurations using `Match` manually. If an imported host has no key path, edit it to add one or choose password authentication. Imported profiles default to strict host-key checking unless the config explicitly requests `accept-new`.

### Reopen a project or a terminal

The host card lists the five most recent remote project directories. Resume the last chat for a directory or start a new one there.

In a project chat, the SSH toolbar shows the host and starting directory. Reconnecting from that chat enters the same directory again. If you change directories manually, the toolbar keeps showing the starting path.

The tmux shortcut creates or attaches to a named session for that host profile. Detach with `Ctrl+B` followed by `D` and reopen the same profile to return while the remote session is still running. Type directly in the terminal. Chat tools can read its output. Chat command execution is available in regular SSH or project chats. A successful new connection replaces that profile's previous plugin connection.

### Use one chat for several hosts

Select two or more hosts and open a shared chat. Save frequently used selections as server sets and reopen a set's latest chat. The shared chat shows how many hosts are online, lets you reconnect offline hosts, and can compare inspection snapshots from connected Linux hosts using key authentication. Command confirmations show the destination host.

### Browse files and inspect hosts

| Feature | What it covers |
| --- | --- |
| Remote files | Browse, preview and download through a separate SSH channel. Save frequently used directories. Compare UTF-8 files up to 256 KiB with a local file or another file on the same host. |
| File transfer queues | Download files in order, batch upload files without conflicts, and retry failures. Rename or confirm replacement when a destination exists. Check the destination after an interrupted upload and compare SHA-256 when available. Uploads are limited to 256 MiB per file and 20 files per batch. |
| Linux diagnostics | Capture filesystem, memory, load and systemd service or timer status. Add optional loopback HTTP and JSON checks. Copy a diagnostic summary from the panel. |
| Resource trends | Enable sampling per host and choose 5 s, 10 s, 30 s, 1 min or 5 min. Samples are taken while connected with the sidebar open and retained for up to 24 hours. Charts update as samples arrive, and history is saved roughly once per minute and when sampling stops. |
| Host organization | Search, group and pin hosts. Back up profiles and favorites, review recent activity, and restore the sidebar width. |

Remote files, transfers and snapshots use key authentication. Add passphrase-protected keys to `ssh-agent` for these operations. Uploads also require a local OpenSSH `sftp` client, a remote SFTP subsystem and permission to write to the destination.

Queues live in the current SSH panel. Select files again after disconnecting or reloading the panel. Pending upload results can still be checked when reopening the file browser.

- **Recent files and folders** keeps the last eight entries per host. Find text in previews, step through matches, and see the current line number.
- Pausing the queue lets the active transfer finish. Resume the queue to start pending work, clear completed items, or retry all failures.
- **Run connection check** in host management reports DNS, handshake, host key, and authentication. The check requires trusted host keys. Password authentication remains interactive.
- Set disk and memory limits and systemd service alerts in inspection settings. Host cards update when you capture a snapshot or enable resource tracking.

After a connection failure, **Copy redacted diagnostics** copies plugin and OpenSSH versions, failure stage, error code, and elapsed time. Host addresses, user details, key paths, and fingerprints stay out of the report.

## Credentials and permissions

Host cards, remote files, edit forms, and import previews hide full IP addresses by default. Use the eye button to reveal them. Native terminal output and explicitly copied or exported data can contain the connection address.

- Passwords and key passphrases are stored in the local DSH credential store. The system OpenSSH client reads the private-key file. Configuration backups contain host profiles and favorites. Set up credentials separately on each device.
- Strict host-key checking requires a verified entry in `known_hosts`. With first-use trust, verify the server fingerprint before relying on the connection.
- Each chat command sent through the plugin requires confirmation. Read-only mode blocks plugin uploads and chat commands. Other tools in the conversation follow DSH's own permissions.
- Complete interactive SSH authentication in the terminal. If you take over a terminal by typing manually, reconnect from the panel before using chat commands again.

## Development

```bash
npm run check
npm test
node scripts/check-pack.mjs
```

Live API tests need DSH running with the plugin loaded. See the [changelog](https://github.com/Laivikto/dsh-ssh-servers/blob/main/CHANGELOG.md) for previous versions. Licensed under [MIT](https://github.com/Laivikto/dsh-ssh-servers/blob/main/LICENSE).
