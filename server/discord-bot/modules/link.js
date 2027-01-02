const fs = require('node:fs');
const { SlashCommandBuilder, MessageFlags } = require('discord.js');

const API = process.env.BLOODED_DISCORD_API || 'http://127.0.0.1:8787/internal/discord';
const CONFIG_PATH = process.env.DISCORD_CONFIG_PATH || '/app/data/discord-bot.json';

function readConfig() {
  try {
    const config = JSON.parse(fs.readFileSync(CONFIG_PATH, 'utf8'));
    return config && typeof config === 'object' ? config : {};
  } catch {
    return {};
  }
}

module.exports = {
  commands: [
    new SlashCommandBuilder()
      .setName('link')
      .setDescription('Connect your Discord account to your Blooded.AC menu')
      .addStringOption((option) => option
        .setName('code')
        .setDescription('The one-time code shown in your Blooded.AC menu')
        .setRequired(true)
        .setMinLength(8)
        .setMaxLength(8))
      .toJSON(),
  ],

  async onCommand(interaction) {
    if (interaction.commandName !== 'link') return false;
    await interaction.deferReply({ flags: MessageFlags.Ephemeral });
    const config = readConfig();
    if (!config.enabled || !config.api_secret || interaction.guildId !== config.guild_id) {
      await interaction.editReply('Account linking is not enabled in this Discord server.');
      return true;
    }
    try {
      const response = await fetch(`${API}/redeem`, {
        method: 'POST',
        headers: {
          'content-type': 'application/json',
          authorization: `Bearer ${config.api_secret}`,
        },
        body: JSON.stringify({
          code: interaction.options.getString('code', true).toUpperCase(),
          discord_user_id: interaction.user.id,
          discord_username: interaction.user.tag || interaction.user.username,
          guild_id: interaction.guildId,
        }),
        signal: AbortSignal.timeout(10000),
      });
      const result = await response.json().catch(() => ({}));
      if (!response.ok || result.ok === false) {
        await interaction.editReply(result.error || 'That code could not be linked. Request a new code in the game.');
        return true;
      }
      await interaction.editReply(result.data?.already_linked
        ? 'This Discord account is already linked to that Blooded.AC account.'
        : 'Your Discord account is now connected to Blooded.AC. You can return to the game.');
    } catch (error) {
      console.error('Account link request failed:', error.message);
      await interaction.editReply('The Blooded.AC server could not be reached. Try again in a moment.');
    }
    return true;
  },
};
