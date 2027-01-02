FROM node:22-alpine
ENV NODE_ENV=production
ENV DATA_DIR=/app/data/discord-bot
WORKDIR /app
RUN apk add --no-cache unzip
COPY source.zip /tmp/blooded-ac-bot.zip
RUN unzip -q /tmp/blooded-ac-bot.zip -d /tmp/bot \
    && cp -a /tmp/bot/blooded-ac-bot/modules /app/ \
    && cp -a /tmp/bot/blooded-ac-bot/lib /app/ \
    && cp /tmp/bot/blooded-ac-bot/info.js /app/info.js \
    && cp /tmp/bot/blooded-ac-bot/package.json /app/package.json \
    && rm -rf /tmp/bot /tmp/blooded-ac-bot.zip
COPY index.js ./index.js
COPY modules/link.js ./modules/link.js
RUN npm install --omit=dev && npm cache clean --force && mkdir -p /app/data/discord-bot
VOLUME /app/data
STOPSIGNAL SIGTERM
CMD ["node", "index.js"]
