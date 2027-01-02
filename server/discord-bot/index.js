require('dotenv').config();

const fs = require('node:fs');
const { Client, GatewayIntentBits, MessageFlags } = require('discord.js');
const { ENV, findChan } = require('./lib/config');
const info = require('./info');
const API = process.env.BLOODED_DISCORD_API || 'http://127.0.0.1:8787/internal/discord';
const CONFIG_PATH = process.env.DISCORD_CONFIG_PATH || '/app/data/discord-bot.json';

const modules = [
  require('./modules/server'),
  require('./modules/verify'),
  require('./modules/apps'),
  require('./modules/moderation'),
  require('./modules/tickets'),
  require('./modules/selfroles'),
  require('./modules/levels'),
  require('./modules/automod'),
  require('./modules/forums'),
  require('./modules/announce'),
  require('./modules/utility'),
  require('./modules/members'),
  require('./modules/link'),
];
const commands = [...modules.flatMap((m) => m.commands ?? []), ...info.commands];
const seen = new Set();
for (const command of commands) {
  if (seen.has(command.name)) throw new Error(`Duplicate command name: ${command.name}`);
  seen.add(command.name);
}

function readConfig() {
  try {
    const value = JSON.parse(fs.readFileSync(CONFIG_PATH, 'utf8'));
    return value && typeof value === 'object' ? value : {};
  } catch {
    return {};
  }
}

async function postInternal(route, body, config) {
  if (!config.api_secret) return;
  try {
    await fetch(`${API}/${route}`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', authorization: `Bearer ${config.api_secret}` },
      body: JSON.stringify(body),
      signal: AbortSignal.timeout(8000),
    });
  } catch (error) {
    console.error('Blooded.AC server connection failed:', error.message);
  }
}

let client = null;
let activeToken = '';
let activeGuildId = '';
let pollBusy = false;
let heartbeatTimer = null;

async function startBot(token) {
  const intents = [GatewayIntentBits.Guilds, GatewayIntentBits.GuildMessages];
  if (ENV.MEMBER_EVENTS) intents.push(GatewayIntentBits.GuildMembers);
  const next = new Client({ intents });
  client = next;
  for (const module of modules) module.init?.(next);
  info.startReleaseWatcher(next, () => next.guilds.cache.map((guild) => findChan(guild, 'changelog')).filter((channel) => channel && channel.isTextBased()));

  async function registerCommands(guild) {
    try {
      await guild.commands.set(commands);
    } catch (error) {
      console.error(`Failed to register commands in ${guild.name}:`, error.message);
    }
  }

  next.once('clientReady', async () => {
    if (client !== next) return;
    console.log(`Logged in as ${next.user.tag} (${commands.length} commands)`);
    const current = readConfig();
    for (const guild of next.guilds.cache.values()) {
      if (guild.id === current.guild_id) await registerCommands(guild);
    }
    next.on('guildCreate', async (guild) => {
      if (guild.id === readConfig().guild_id) await registerCommands(guild);
    });
    if (heartbeatTimer) clearInterval(heartbeatTimer);
    const heartbeat = async () => {
      const currentConfig = readConfig();
      if (client !== next || !currentConfig.enabled || !currentConfig.token) return;
      const inConfiguredGuild = !!currentConfig.guild_id && next.guilds.cache.has(currentConfig.guild_id);
      await postInternal('heartbeat', {
        guild_id: inConfiguredGuild ? currentConfig.guild_id : '',
        username: next.user.tag,
        user_id: next.user.id,
      }, currentConfig);
    };
    await heartbeat();
    heartbeatTimer = setInterval(heartbeat, 25000);
    heartbeatTimer.unref?.();
  });
  next.on('interactionCreate', async (interaction) => {
    try {
      if (!interaction.inGuild()) return;
      if (interaction.isChatInputCommand()) {
        if (info.isInfoCommand(interaction.commandName)) return void (await info.runInfoCommand(interaction));
        for (const module of modules) if (await module.onCommand?.(interaction)) return;
      } else if (interaction.isButton() || interaction.isModalSubmit() || interaction.isStringSelectMenu()) {
        for (const module of modules) if (await module.onComponent?.(interaction)) return;
      }
    } catch (error) {
      console.error('Interaction error:', error);
      const message = 'Something went wrong. Check the bot permissions and try again.';
      try {
        if (interaction.deferred) await interaction.editReply(message);
        else if (!interaction.replied) await interaction.reply({ content: message, flags: MessageFlags.Ephemeral });
      } catch {}
    }
  });
  next.on('error', (error) => console.error('Discord client error:', error.message));
  try {
    await next.login(token);
  } catch (error) {
    if (client === next) {
      client = null;
      activeToken = '';
      activeGuildId = '';
    }
    next.destroy();
    console.error('Discord bot login failed:', error.message);
  }
}

async function syncBot() {
  if (pollBusy) return;
  pollBusy = true;
  try {
    const config = readConfig();
    const wanted = config.enabled && typeof config.token === 'string' ? config.token : '';
    const wantedGuildId = wanted ? String(config.guild_id || '') : '';
    if (wanted === activeToken && wantedGuildId === activeGuildId) return;
    activeToken = wanted;
    activeGuildId = wantedGuildId;
    if (heartbeatTimer) {
      clearInterval(heartbeatTimer);
      heartbeatTimer = null;
    }
    const previous = client;
    client = null;
    if (previous) {
      try { previous.destroy(); } catch {}
    }
    if (!wanted) {
      console.log('Discord bot is disabled or no token is configured');
      return;
    }
    console.log('Starting Discord bot');
    await startBot(wanted);
  } finally {
    pollBusy = false;
  }
}

process.on('unhandledRejection', (error) => console.error('Unhandled rejection:', error));
process.on('SIGTERM', () => { if (heartbeatTimer) clearInterval(heartbeatTimer); if (client) client.destroy(); process.exit(0); });
process.on('SIGINT', () => { if (heartbeatTimer) clearInterval(heartbeatTimer); if (client) client.destroy(); process.exit(0); });
syncBot();
setInterval(syncBot, 4000).unref?.();
