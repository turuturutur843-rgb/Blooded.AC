# Blooded.AC self-hosted service

This replaces the external service used by the `src/Net` client. It provides the registration/session API, the WebSocket room-presence channel, shared Goop build storage, update-build notifications, and a staff panel protected by account authentication.

## Start it

Use Python 3.10 or newer. From this folder:

Run `start.bat` to create the virtual environment, install dependencies and start the server. On first run it copies `.env.example` to `.env`. Edit that file before exposing the service publicly. You can also run it manually in PowerShell:

```powershell
Copy-Item .env.example .env
notepad .env
py -3 -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements.txt
.\.venv\Scripts\python.exe server.py
```

On first start, the console prints a generated staff username/password. Save both. After signing in, the panel displays the one-time 156-digit owner claim key. The panel is at `http://127.0.0.1:8787/staff/`. Its SQLite database and secrets are stored in `server/data/`; do not publish that folder or add it to source control.

Set `BLOODED_PANEL_USER` and a long unique `BLOODED_PANEL_PASSWORD` in `.env` before first start to choose the staff login yourself. Leave the password blank to have the server generate one and print it once. The server reads `.env` automatically; environment variables already set by the operating system take priority. `server-secrets.json` is created with restrictive file permissions where the OS supports them. If `BLOODED_PANEL_PASSWORD` is set, its password hash is refreshed at startup.

## Ubuntu Docker deployment with Tailscale (recommended)

The interactive installer can install Docker Engine and Compose v2 if they are missing. Kernel-mode Tailscale also needs the host TUN device; the installer attempts `modprobe tun` if needed.

This deployment runs the webserver in Docker and gives it a dedicated Tailscale identity. The `blooded-ac` application container shares the network namespace of the `tailscale` sidecar. No web port is published on the Ubuntu host. By default, the API and staff panel are reachable only through your tailnet. You can optionally enable Tailscale Funnel to publish the service publicly over HTTPS.

### 1. Prepare Tailscale

In the Tailscale admin console, create an authentication key for this persistent server. Prefer a reusable, non-ephemeral key. Keep it private. The Compose stack stores the logged-in Tailscale state in a named Docker volume so the node identity survives container recreation.

### 2. Interactive setup (recommended)

Run the interactive installer from this `server/` directory:

```bash
chmod +x setup.sh
./setup.sh
```

It asks for your Tailscale auth key, Tailscale device name, staff username and password, and whether you want public Funnel access. It can install Docker using Docker's official install script if Docker is missing, writes a private `server/.env` file with mode `600`, builds the containers and starts the stack. Existing `.env` files are backed up before replacement.

Choose **No** for private tailnet-only access. Choose **Yes** only if you want the entire web service published to the public internet. The script asks you to type `PUBLIC` to confirm. For Funnel, your tailnet must have MagicDNS and HTTPS certificates enabled and allow Funnel in its policy; see the [Tailscale Funnel requirements](https://tailscale.com/docs/features/tailscale-funnel). If Funnel cannot be enabled automatically, the script prints the command to retry after fixing the tailnet policy.

You can also configure `.env` manually using `.env.docker.example`; never commit or share `.env`.

### 3. Start the stack manually

```bash
docker compose up -d --build
```

Check the containers and logs:

```bash
docker compose ps
docker compose logs -f tailscale blooded-ac
```

Get the server's Tailscale IPv4 address:

```bash
docker compose exec tailscale tailscale ip -4
```

Open the staff panel from a device connected to the same tailnet (private mode):

```text
http://TAILSCALE_IP:8787/staff/
```

Replace `TAILSCALE_IP` with the address printed by the command. The API and WebSocket endpoint are available on the same host and port. The Docker Compose file intentionally has no `ports:` mapping. Do not add one unless you deliberately want to expose the service outside Tailscale.

### 4. Build the game client for this server

Use the Tailscale IP printed above when compiling the Android library:

```powershell
.\build.ps1 -ServerHost "100.x.y.z" -ServerPort 8787 -ServerSecure:$false
```

Replace `100.x.y.z` with the actual Tailscale IP. Do not add `-ServerSecure` for this direct tailnet-IP setup: the application uses HTTP/WebSocket inside Tailscale's encrypted private network. The headset running the game client must itself be connected to the same tailnet and allowed to reach this node on TCP port `8787`.

### 5. Manage the stack

```bash
# Stop containers but preserve server data and Tailscale identity
docker compose down

# Start again
docker compose up -d

# Rebuild after changing server source
docker compose up -d --build

# Follow logs
docker compose logs -f
```

Do not use `docker compose down -v` for normal shutdown: `-v` deletes the persistent server database and the Tailscale identity volume. Keep the Tailscale node restricted with your tailnet access-control policy, and never share the auth key or `.env` file.

## Connect the game client

The current deployment uses Tailscale Funnel at `https://blooded-ac.taile72e9a.ts.net/`. The project defaults (`build.ps1` and CMake) are configured for that exact public endpoint: HTTPS on port `443`. From the project root on Windows, build the Android library with:

```powershell
.\build.ps1
```

To explicitly pass the current endpoint instead of relying on the defaults:

```powershell
.\build.ps1 -ServerHost "blooded-ac.taile72e9a.ts.net" -ServerPort 443 -ServerSecure:$true
```

The public staff panel is `https://blooded-ac.taile72e9a.ts.net/staff/`; the game API is under `https://blooded-ac.taile72e9a.ts.net/ac/api/`. **Funnel is public internet access**, not private tailnet-only access. Keep the staff password strong and unique. Anyone can reach the login and API endpoints, although staff actions still require authentication.

For a plain LAN test without TLS:

```powershell
.\build.ps1 -ServerHost "192.168.1.20" -ServerPort 8787 -ServerSecure:$false
```

The first successful connection that sends the owner claim key is promoted to Owner. Create `files/Blooded.AC/owner.txt` on that headset and put the one-time key in it. The game client removes the file after the server accepts the claim. If the owner key has already been claimed, assign Admin/Owner roles using the staff panel.

The client expects the server at the hostname, port and TLS setting used at build time. The current defaults target the public Funnel hostname above. For private access instead, build with the Tailscale IP and port `8787`, and omit `-ServerSecure`; the headset must be signed into the same tailnet.

## Public hosting without the Docker/Tailscale setup

Do not expose the plain HTTP panel directly to the internet. For a non-Tailscale deployment, run this service on localhost and put it behind HTTPS. With Caddy installed and DNS pointing to the host, copy `Caddyfile.example`, replace the domain, and run Caddy. Set `BLOODED_COOKIE_SECURE=1` when using HTTPS. Build the game client with the public hostname, port `443`, and TLS enabled (`-ServerSecure:$true` when using the PowerShell build script).

Keep the firewall closed for port `8787` from the public internet; only the reverse proxy should reach it. Back up `server/data/` securely.

## Discord account linking

The Docker stack includes a Discord bot sidecar built from the bot package in `server/discord-bot/source.zip`. It shares the persistent `blooded-data` volume with the API service and calls the API through the private loopback interface. The bot token and an internal API secret are stored in `data/discord-bot.json` with mode `600`; neither value is returned to the staff panel or game clients.

Open the staff panel's **Discord** tab, enter the bot token, the Discord server ID, and an invite URL, then enable and save Discord linking. The bot polls the private settings file and starts automatically. Its slash command is `/link CODE`. A code is single-use and expires after five minutes. Link records are stored in the server SQLite database and persist across container rebuilds while the existing Blooded.AC account is retained. Reinstalling the game may create a new local account and therefore require linking that account again.

The player-facing gate is applied to Dev Mode, prefab features, themes, and menu customization pages. Players can still use the rest of the menu without Discord. The game client sends no Discord token or Discord user credentials; the bot redeems the short-lived code with the server over the private container network.

Rebuild the stack with `docker compose up -d --build`. Check the sidecar with `docker compose logs -f blooded-discord`.

## Blood Bot AI and Fish Audio

Sign in to the staff panel and open **AI & Voice**. Fish Audio and the AI provider are configured there; API keys remain on the server and are stored in the private `data/bot-services.json` file with restrictive permissions. The Docker deployment keeps this file in the persistent `blooded-data` volume.

For Fish Audio, enter an API key with text-to-speech permission, a voice Model ID / `reference_id`, and a supported model. Enable Fish Audio and save. In the game menu, open Blood Bot settings and choose **Fish Audio** under **Bot Voice**. Choosing **Original** keeps the built-in local voice. If the Fish Audio service is unavailable, the client falls back to Original.

For AI fallback, choose Responses API for OpenAI (default) or Chat Completions for local OpenAI-compatible servers. Enter the API base URL (for example `https://api.openai.com/v1`), API key and model name, then enable AI and save. OpenAI defaults to `gpt-6-luna`. The normal Blood Bot parser still handles commands it understands. Only a named command it cannot interpret or confidently match is sent to the configured model.

When the gateway runs in another Docker Compose project on the same Linux host, connect Blooded to the gateway's Docker network. Start the gateway stack first so its network exists. The default network name for a Compose project in `/DATA/gateway` is usually `gateway_default`; check with `docker network ls`. If it has a different name, set `AI_GATEWAY_NETWORK=your_network_name` in `server/.env`.

Start Blooded with the optional gateway overlay:

```bash
docker compose -f docker-compose.yml -f docker-compose.gateway.yml up -d --build
```

The overlay attaches the Tailscale sidecar (whose network namespace Blooded shares) to the gateway network. Set the AI API base URL to `http://catgpt:8000/v1`, using the gateway container/service name `catgpt`. The API key entered here must match the gateway's configured API token (not the provider's upstream key). The regular `docker compose up -d --build` command remains unchanged for deployments that do not use the gateway.

The client sends the full item catalog for its current build, including item IDs and display names. The model must return one JSON object. The supported actions are normal spawns using exact item IDs, or small multi-part inventions built from catalog items:

```json
{
  "reply": "I made a little boat from the available parts.",
  "actions": [
    {
      "type": "invention",
      "name": "Boat",
      "rootItem": {
        "itemID": "item_wood_pallet",
        "stuckChildren": [
          {
            "item": { "itemID": "item_plank" },
            "subParentID": 0,
            "pos": [0, 0, 1],
            "rot": [0, 0, 0, 1],
            "posePos": [0, 0, 0],
            "poseRot": [0, 0, 0, 1],
            "wasDynamicStuck": false
          }
        ]
      }
    }
  ]
}
```

- `reply` is the sentence Blood Bot speaks.
- Use `type: "spawn"` for a normal item with `item_id` (an exact catalog ID) and `count` (1–250).
- Use `type: "invention"` for a multi-part construction. `rootItem` is the game's loadout-item JSON; `stuckChildren` attaches more real catalog items with relative positions and rotations. Builds are limited to a root and flat attached parts; the server normalizes rotations and fills default game state.
- This example uses actual catalog IDs: `item_wood_pallet` and `item_plank`. The model must choose only IDs from the complete catalog passed by the client.

The server checks every generated item ID and build field, and the game validates the whole construction again before saving a Blood Bot AI invention JSON file and loading it through the game's own invention parser. Unknown IDs, unsafe prefabs, invalid coordinates, excessive part counts and unsupported action types are discarded. Generated JSON is data only; it is never executed as code. Do not copy API keys into the game client or commit `data/bot-services.json`.

## Staff panel features

- Live connected-user count and account list.
- Assign Menu, Admin or Owner roles.
- Ban and unban account IDs; bans are enforced during session creation and active connections are disconnected.
- Broadcast an announcement to connected clients.
- Monitor and stop global in-game events for every connected client, regardless of room.
- Set the current build number and immediately notify connected clients.
- Create custom player roles with an uploaded PNG, JPG, WebP or sanitized SVG badge, assign them to accounts, and remove roles.
- Review and remove shared Goop builds.
- Configure server-side Fish Audio voice and OpenAI-compatible AI fallback for Blood Bot.
- Review recent staff/server actions.

Custom role images and names appear above assigned players in-game for clients running a build that supports custom roles. PNG, JPG, WebP and SVG uploads are normalized to a small PNG for the game client. Built-in Owner and Admin badges take priority. The staff role manager also previews every badge.

The current game client does not send platform display names to the server, so accounts are shown by their generated account IDs and optional room/player identifiers.

## Protocol

The service implements the current client endpoints:

- `POST /ac/api/register`
- `POST /ac/api/session`
- `GET /ac/api/ws?t=...` (WebSocket)

The WebSocket accepts `hello` and `room` messages and supports `build_save`, `build_get`, `build_delete`, `show_play` and `show_stop`. Active events are a single global state: the server broadcasts them to every connected client across all rooms and sends the current state to newly connected clients. The staff panel can inspect and stop the active event. Event files are served through `GET /ac/api/event/{show}/{filename}`, which proxies the approved event assets through the Blooded.AC website domain. Server messages include `welcome`, `online`, `room`, `show`, `role`, `build`, `banned` and `announcement`.
