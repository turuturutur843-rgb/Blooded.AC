FROM python:3.12-slim

ENV PYTHONDONTWRITEBYTECODE=1 \
    PYTHONUNBUFFERED=1 \
    BLOODED_HOST=0.0.0.0 \
    BLOODED_PORT=8787 \
    BLOODED_DATA=/app/data

WORKDIR /app

COPY requirements.txt ./requirements.txt
RUN pip install --no-cache-dir --upgrade pip \
    && pip install --no-cache-dir -r requirements.txt \
    && groupadd --system --gid 10001 blooded \
    && useradd --system --uid 10001 --gid blooded --home-dir /app blooded \
    && mkdir -p /app/data \
    && chown -R blooded:blooded /app

COPY --chown=blooded:blooded server.py ./server.py
COPY --chown=blooded:blooded web ./web
COPY --chown=blooded:blooded events ./events

USER blooded:blooded
EXPOSE 8787

CMD ["python", "server.py"]
