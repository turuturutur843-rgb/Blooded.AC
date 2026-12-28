#!/usr/bin/env bash
set -Eeuo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
CYAN='\033[0;36m'
RESET='\033[0m'

say() { printf "${CYAN}%s${RESET}\n" "$*"; }
ok() { printf "${GREEN}%s${RESET}\n" "$*"; }
warn() { printf "${YELLOW}%s${RESET}\n" "$*"; }
die() { printf "${RED}ERROR:${RESET} %s\n" "$*" >&2; exit 1; }

trap 'rc=$?; printf "\\n${RED}Setup failed on line %s (exit %s).${RESET}\\n" "$LINENO" "$rc" >&2; exit "$rc"' ERR

[[ -f docker-compose.yml && -f Dockerfile ]] || die "Run this script from the extracted Blooded.AC-main/server directory."

printf '\n'
say '========================================='
say '       Blooded.AC Docker Setup'
say '========================================='
printf '\nThis will configure the server, Tailscale and staff panel, then build and start Docker.\n'
printf 'Your Tailscale auth key and staff password are stored in server/.env with owner-only permissions.\n\n'

# Docker installation and command permissions.
if ! command -v docker >/dev/null 2>&1; then
    warn 'Docker is not installed.'
    read -r -p 'Install Docker Engine and the Compose plugin using Docker official install script? [y/N]: ' install_docker
    [[ "$install_docker" =~ ^[Yy]([Ee][Ss])?$ ]] || die 'Docker is required. Install it, then run setup.sh again.'
    if ! command -v curl >/dev/null 2>&1; then
        if [[ "$EUID" -eq 0 ]]; then apt-get update && apt-get install -y curl; else sudo apt-get update && sudo apt-get install -y curl; fi
    fi
    curl -fsSL https://get.docker.com -o /tmp/blooded-get-docker.sh
    if [[ "$EUID" -eq 0 ]]; then sh /tmp/blooded-get-docker.sh; else sudo sh /tmp/blooded-get-docker.sh; fi
    rm -f /tmp/blooded-get-docker.sh
fi

if ! docker compose version >/dev/null 2>&1; then
    warn 'Docker Compose v2 is not available.'
    if [[ "$EUID" -eq 0 ]]; then
        apt-get update
        apt-get install -y docker-compose-plugin || apt-get install -y docker-compose-v2
    elif command -v sudo >/dev/null 2>&1; then
        sudo apt-get update
        sudo apt-get install -y docker-compose-plugin || sudo apt-get install -y docker-compose-v2
    else
        die 'Install the Docker Compose v2 plugin, then run setup.sh again.'
    fi
fi

declare -a DC=(docker compose)
declare -a DOCKER=(docker)
if ! docker info >/dev/null 2>&1; then
    if command -v sudo >/dev/null 2>&1 && sudo docker info >/dev/null 2>&1; then
        DC=(sudo docker compose)
        DOCKER=(sudo docker)
    else
        die 'Docker daemon is not reachable. Start Docker with: sudo systemctl enable --now docker'
    fi
fi

if [[ ! -c /dev/net/tun ]]; then
    warn '/dev/net/tun is missing; attempting to load the TUN kernel module.'
    if [[ "$EUID" -eq 0 ]]; then modprobe tun || true; else sudo modprobe tun || true; fi
fi
[[ -c /dev/net/tun ]] || die '/dev/net/tun is unavailable. Enable TUN support on the Ubuntu host, then rerun setup.sh.'

printf '\n'
say '1/5 — Tailscale connection'
printf 'Create an auth key at https://login.tailscale.com/admin/settings/keys\n'
printf 'For this persistent server, use a reusable key and keep it private.\n'
while :; do
    read -r -s -p 'Tailscale auth key: ' TS_AUTHKEY
    printf '\n'
    [[ -n "$TS_AUTHKEY" ]] || { warn 'The auth key cannot be empty.'; continue; }
    [[ "$TS_AUTHKEY" == tskey-* ]] || warn 'That does not look like a Tailscale auth key; continuing only if you are sure.'
    break
done

read -r -p 'Tailscale device name [blooded-ac]: ' TS_HOSTNAME
TS_HOSTNAME="${TS_HOSTNAME:-blooded-ac}"
TS_HOSTNAME="$(printf '%s' "$TS_HOSTNAME" | tr '[:upper:]' '[:lower:]')"
[[ "$TS_HOSTNAME" =~ ^[a-z0-9]([a-z0-9-]{0,61}[a-z0-9])?$ ]] || die 'Device name must be a DNS-style name (letters, numbers and hyphens; 1–63 characters).'

printf '\n'
say '2/5 — Staff panel account'
read -r -p 'Staff username [admin]: ' BLOODED_PANEL_USER
BLOODED_PANEL_USER="${BLOODED_PANEL_USER:-admin}"
[[ "$BLOODED_PANEL_USER" =~ ^[A-Za-z0-9_.@-]{3,64}$ ]] || die 'Username must be 3–64 characters and use letters, numbers, dot, underscore, @ or hyphen.'

while :; do
    read -r -s -p 'Staff panel password (minimum 16 characters): ' BLOODED_PANEL_PASSWORD
    printf '\n'
    (( ${#BLOODED_PANEL_PASSWORD} >= 16 )) || { warn 'Use at least 16 characters.'; continue; }
    read -r -s -p 'Confirm staff panel password: ' BLOODED_PANEL_PASSWORD_CONFIRM
    printf '\n'
    [[ "$BLOODED_PANEL_PASSWORD" == "$BLOODED_PANEL_PASSWORD_CONFIRM" ]] || { warn 'Passwords did not match; try again.'; unset BLOODED_PANEL_PASSWORD_CONFIRM; continue; }
    unset BLOODED_PANEL_PASSWORD_CONFIRM
    break
done

printf '\n'
say '3/5 — Public access choice'
printf 'Private mode: only devices on your Tailscale network can reach the server.\n'
printf 'Funnel mode: publishes the API and staff panel to the public internet over HTTPS. Anyone can reach the login/API endpoints; the panel still requires your staff password.\n\n'
while :; do
    read -r -p 'Enable public Tailscale Funnel on HTTPS port 443? [y/N]: ' funnel_answer
    case "$funnel_answer" in
        [Yy]|[Yy][Ee][Ss]) ENABLE_FUNNEL=1; break ;;
        ''|[Nn]|[Nn][Oo]) ENABLE_FUNNEL=0; break ;;
        *) warn 'Enter y or n.' ;;
    esac
done

if [[ "$ENABLE_FUNNEL" == 1 ]]; then
    printf '\n'
    warn 'PUBLIC INTERNET WARNING'
    warn 'The complete Blooded.AC web service, including its staff login page and game API, will be reachable from the internet.'
    warn 'Use a unique strong staff password. Keep the server updated and do not reuse this password elsewhere.'
    read -r -p 'Type PUBLIC to confirm you want public access: ' public_confirm
    [[ "$public_confirm" == 'PUBLIC' ]] || die 'Public Funnel was not confirmed. Rerun setup.sh and choose private access, or confirm PUBLIC.'
    BLOODED_COOKIE_SECURE=1
else
    BLOODED_COOKIE_SECURE=0
fi

printf '\n'
say '4/5 — Save configuration'
if [[ -f .env ]]; then
    backup=".env.backup.$(date +%Y%m%d-%H%M%S)"
    cp -p .env "$backup"
    warn "Existing .env backed up to $backup"
fi

# Quote values as single-quoted Compose .env values; escape literal backslashes and quotes.
env_quote() {
    local value="$1"
    value="${value//\\/\\\\}"
    value="${value//\'/\\\'}"
    printf "'%s'" "$value"
}

umask 077
{
    printf 'TS_AUTHKEY=%s\n' "$(env_quote "$TS_AUTHKEY")"
    printf 'TS_HOSTNAME=%s\n' "$(env_quote "$TS_HOSTNAME")"
    printf 'BLOODED_PANEL_USER=%s\n' "$(env_quote "$BLOODED_PANEL_USER")"
    printf 'BLOODED_PANEL_PASSWORD=%s\n' "$(env_quote "$BLOODED_PANEL_PASSWORD")"
    printf 'BLOODED_COOKIE_SECURE=%s\n' "$BLOODED_COOKIE_SECURE"
} > .env
chmod 600 .env
unset TS_AUTHKEY BLOODED_PANEL_PASSWORD
ok 'Configuration saved to .env (permissions 600).'

printf '\n'
say '5/5 — Build and start containers'
"${DC[@]}" config -q
"${DC[@]}" up -d --build

say 'Waiting for Tailscale and Blooded.AC to become ready...'
TAILSCALE_IP=''
APP_READY=0
APP_CONTAINER_ID="$("${DC[@]}" ps -q blooded-ac 2>/dev/null | head -n 1 || true)"
[[ -n "$APP_CONTAINER_ID" ]] || die 'The Blooded.AC container was not created.'
for attempt in $(seq 1 90); do
    TAILSCALE_IP="$("${DC[@]}" exec -T tailscale tailscale ip -4 2>/dev/null | tr -d '\r' | head -n 1 || true)"
    APP_HTTP_READY=0
    if [[ -n "$TAILSCALE_IP" ]] && "${DC[@]}" exec -T blooded-ac python -c "import urllib.request; urllib.request.urlopen('http://127.0.0.1:8787/healthz', timeout=2).read()" >/dev/null 2>&1; then
        APP_HTTP_READY=1
    fi
    APP_CONTAINER_HEALTH="$("${DOCKER[@]}" inspect --format '{{.State.Health.Status}}' "$APP_CONTAINER_ID" 2>/dev/null || true)"
    if [[ -n "$TAILSCALE_IP" && "$APP_HTTP_READY" == 1 && "$APP_CONTAINER_HEALTH" == healthy ]]; then
        APP_READY=1
        break
    fi
    sleep 2
done
if [[ -z "$TAILSCALE_IP" || "$APP_READY" != 1 ]]; then
    warn 'The containers did not become healthy. Recent logs follow:'
    "${DC[@]}" ps || true
    "${DC[@]}" logs --tail=80 tailscale blooded-ac || true
    die 'Setup could not verify healthy Docker state, the Blooded.AC health endpoint and Tailscale connectivity. Fix the issue shown above, then run ./setup.sh again.'
fi

printf '\n'
if [[ "$ENABLE_FUNNEL" == 1 ]]; then
    say 'Enabling Tailscale Funnel...'
    if "${DC[@]}" exec -T tailscale tailscale funnel --bg --https=443 --yes 8787; then
        sleep 2
        FUNNEL_STATUS="$("${DC[@]}" exec -T tailscale tailscale funnel status 2>&1 || true)"
        FUNNEL_DNS="$("${DC[@]}" exec -T tailscale tailscale status --json 2>/dev/null | python3 -c 'import json,sys; print(json.load(sys.stdin).get("Self",{}).get("DNSName", "").rstrip("."))' 2>/dev/null || true)"
        if [[ "$FUNNEL_STATUS" == *https://* ]]; then
            ok 'Tailscale reports a public HTTPS Funnel endpoint:'
            printf '%s\n' "$FUNNEL_STATUS"
            if [[ -n "$FUNNEL_DNS" ]]; then
                printf '\nPublic staff panel: https://%s/staff/\n' "$FUNNEL_DNS"
                printf 'Public server API:  https://%s/ac/api/\n' "$FUNNEL_DNS"
                printf '\nBuild the game client for Funnel with:\n'
                printf '  .\\build.ps1 -ServerHost "%s" -ServerPort 443 -ServerSecure:$true\n' "$FUNNEL_DNS"
            fi
            warn 'Funnel is public. Do not treat the Tailscale URL as private access.'
        else
            warn 'The Funnel command returned, but Tailscale does not report a public HTTPS endpoint yet:'
            printf '%s\n' "$FUNNEL_STATUS"
            warn 'Check MagicDNS, HTTPS certificates and the funnel node attribute in your Tailscale policy, then retry the command shown in the README.'
        fi
    else
        warn 'Funnel could not be enabled automatically.'
        warn 'Check the Tailscale admin policy: enable MagicDNS, HTTPS certificates and the funnel node attribute, then run:'
        printf '  docker compose exec tailscale tailscale funnel --bg --https=443 --yes 8787\n'
        printf 'Then check: docker compose exec tailscale tailscale funnel status\n'
    fi
else
    "${DC[@]}" exec -T tailscale tailscale funnel reset >/dev/null 2>&1 || true
    ok 'Funnel is not enabled; access stays private to your tailnet.'
    printf 'Private staff panel: http://%s:8787/staff/\n' "$TAILSCALE_IP"
    printf '\nBuild the game client for private tailnet access with:\n'
    printf '  .\\build.ps1 -ServerHost "%s" -ServerPort 8787 -ServerSecure:$false\n' "$TAILSCALE_IP"
fi

printf '\n'
ok 'Blooded.AC setup finished. Tailscale and Blooded.AC are healthy.'
printf 'Container status: '; "${DC[@]}" ps --format 'table {{.Service}}\t{{.Status}}'
printf '\nUseful commands:\n'
printf '  docker compose logs -f\n'
printf '  docker compose restart\n'
printf '  docker compose down       # keeps database and Tailscale identity\n'
printf '\nDo NOT run docker compose down -v unless you intend to delete persistent data.\n'
