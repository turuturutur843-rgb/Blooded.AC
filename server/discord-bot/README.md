# Blooded.AC Discord bot integration

This container runs the supplied Discord community bot and the account-link command. The source archive is unpacked during the image build. The bot reads its token and internal API secret from the shared private data volume and does not use a committed .env file.

The slash command is /link CODE. Codes are one-time and expire after five minutes.