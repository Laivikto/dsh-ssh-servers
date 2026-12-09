# SSH Servers for DeepSeek Harness

Manage remote hosts from the DSH Desktop sidebar. Open a chat in a remote project, work with several servers in one conversation, or resume a tmux session.

[简体中文](https://github.com/Laivikto/dsh-ssh-servers/blob/main/README.zh.md) · [npm](https://www.npmjs.com/package/@laivikto/dsh-ssh-servers) · [Releases](https://github.com/Laivikto/dsh-ssh-servers/releases) · [Report an issue](https://github.com/Laivikto/dsh-ssh-servers/issues)

## New in 2.3.0

| What you want to do | Where to start |
| --- | --- |
| Bring existing SSH hosts into DSH | Open **Backup and restore → Import from ~/.ssh/config**, review the preview, and import the selected hosts. |
| Work on a remote project from chat | Connect with a private key, open **Remote files**, enter the project directory, and choose **Start chat in this directory**. |
| Resume a running terminal job | Open **Manage host → Open or resume tmux terminal** on a server with tmux installed. |

## Install and connect

In DSH Desktop, open **Settings → Plugins → Add plugin** and enter `@laivikto/dsh-ssh-servers`. Restart DSH after installing. If you prefer the DSH CLI, run:

```bash
dsh plugin add @laivikto/dsh-ssh-servers
```

For a named profile, add `--profile desktop` before `plugin`, replacing `desktop` with the profile name. To upgrade, use the plugin manager or run `dsh plugin update`, then restart DSH. The sidebar footer shows the versions loaded by the UI and backend.

The package declares DSH `0.2.2-rc.1` or later and Node.js `22.13.0` or later. Use system OpenSSH 7.6 or later. On Windows and macOS, the DSH Desktop file picker helps locate a private key.

1. Click the **SSH** icon in the chat toolbar and add a host. Enter its address, port and username, then choose a local private key or password authentication.
2. Choose a host-key policy and connect. The host card shows the connection state and copies an inspection prompt to the clipboard.
3. Choose **Open new chat** when you are ready. To resume an existing chat, return to it first and choose **Reconnect in this chat**.

## Working with servers

### Import an OpenSSH configuration

The importer reads the current user's `~/.ssh/config` (on Windows, `%USERPROFILE%\.ssh\config`). It recognizes named `Host` aliases, matching wildcard defaults, `HostName`, `Port`, `User` and one `IdentityFile`. The preview flags aliases that depend on unsupported directives such as `ProxyJump` or `Include`. Configure those hosts manually, including configurations that use `Match`. If an imported host has no key path, edit it to add one or choose password authentication. Imported profiles default to strict host-key checking unless the config explicitly requests `accept-new`.

### Reopen a project or a terminal

In a project chat, the SSH toolbar shows the host and starting directory. Reconnecting from that chat enters the same directory again. If you change directories manually, the toolbar keeps showing the starting path.

The tmux shortcut creates or attaches to a named session for that host profile. Detach with `Ctrl+B` followed by `D` and reopen the same profile to return while the remote session is still running. Type directly in the terminal. Chat tools can read its output. Chat command execution is available in regular SSH or project chats. A successful new connection replaces that profile's previous plugin connection.

### Use one chat for several hosts

Select two or more hosts and open a shared chat. Save frequently used selections as server sets and reopen a set's latest chat. The shared chat shows how many hosts are online, lets you reconnect offline hosts, and can compare inspection snapshots from connected Linux hosts using key authentication. Command confirmations show the destination host.

### Browse files and inspect hosts

| Feature | What it covers |
| --- | --- |
| Remote files | Browse, preview and download through a separate SSH channel. Save frequently used directories. Compare UTF-8 files up to 256 KiB with a local file or another file on the same host. |
| SFTP upload | Check the destination, confirm each file, and choose whether to rename or replace it. The limit is 32 MB per file and 20 files per batch. |
| Linux diagnostics | Capture filesystem, memory, load and systemd service or timer status. Add optional loopback HTTP and JSON checks. Copy a diagnostic summary from the panel. |
| Resource trends | Enable sampling per host and choose 5 s, 10 s, 30 s, 1 min or 5 min. Samples are taken while connected with the sidebar open and retained for up to 24 hours. |
| Host organization | Search, group and pin hosts. Back up profiles and favorites, review recent activity, and restore the sidebar width. |

Remote files, transfers and snapshots use key authentication. Add passphrase-protected keys to `ssh-agent` for these operations. Uploads also require a local OpenSSH `sftp` client, a remote SFTP subsystem and permission to write to the destination.

## Credentials and permissions

- Passwords and key passphrases are stored in the local DSH credential store. The system OpenSSH client reads the private-key file. Configuration backups contain host profiles and favorites. Set up credentials separately on each device.
- Strict host-key checking requires a verified entry in `known_hosts`. With first-use trust, verify the server fingerprint before relying on the connection. IPv4 and IPv6 addresses are masked in the panel by default.
- Each chat command sent through the plugin requires confirmation. Read-only mode blocks plugin uploads and chat commands. Other tools in the conversation follow DSH's own permissions.
- Complete interactive SSH authentication in the terminal. If you take over a terminal by typing manually, reconnect from the panel before using chat commands again.

## Development

```bash
npm run check
npm test
node scripts/check-pack.mjs
```

Live API tests need DSH running with the plugin loaded. See the [changelog](https://github.com/Laivikto/dsh-ssh-servers/blob/main/CHANGELOG.md) for previous versions. Licensed under [MIT](https://github.com/Laivikto/dsh-ssh-servers/blob/main/LICENSE).
