# Обзор и архитектура

Этот репозиторий — HTTP-backend **Parmigiano Chat**.  
Он разделён на несколько процессов: HTTP, Redis, Postgres, RabbitMQ, S3.

## Как запускать (через infra, не отсюда)

Полный стек поднимайте из **[parmigiano-infra](https://github.com/parmigiano/parmigiano-infra)**.  
Там живут Postgres, Redis, общая Docker-сеть `parmigiano-net` и оркестрация HTTP + TCP.

Репозитории должны лежать **рядом**:

```
parmigiano-infra/     # запускать отсюда
parmigiano-http/      # этот репозиторий
parmigiano-tcp/
```

Дальше:

```bash
cd parmigiano-infra
make up ENV=dev          # infra + HTTP + TCP
# или только HTTP, когда infra уже поднята:
make up-infra
make up-http ENV=dev
```

Полезные команды (всегда из `parmigiano-infra`):

| Команда | Смысл |
|---------|--------|
| `make up ENV=dev` | Сеть `parmigiano-net`, Postgres/Redis, затем HTTP и TCP |
| `make up-http ENV=dev` | Compose этого репо (`docker-compose.dev.yml`) |
| `make logs-http ENV=dev` | Логи HTTP-стека |
| `make down ENV=dev` | Остановить стеки (тома сохраняются) |
| `make up ENV=prod` | То же с `docker-compose.prod.yml` |

Не используйте `docker compose -f docker-compose.dev.yml up` из `parmigiano-http` как обычный способ запуска: Postgres/Redis и сеть поднимает infra. Compose-файлы здесь нужны, чтобы infra их вызывала.

Env-файлы готовьте **в этом репо** до `make up-http`:

```bash
cp http-service/http-server/.env.example http-service/http-server/.env
cp http-service/auth-server/.env.example http-service/auth-server/.env
```

Swagger после старта:

- Auth: `http://localhost:8081/api/v2/doc.api/swagger/gui`
- HTTP: `http://localhost:8080/api/v2/doc.api/swagger/gui`

## Структура репозитория

```
parmigiano-http/
├── http-service/
│   ├── auth-server/     # API аутентификации (C)
│   ├── http-server/     # основной API продукта (C)
│   ├── share/postgres/  # общий Postgres-пул и выполнение запросов
│   └── share/redis/     # общий пул соединений Redis
├── nsfw-service/        # sidecar модерации картинок (Node.js)
├── profanity-service/   # sidecar модерации текста (Python)
├── docker-compose.dev.yml
├── docker-compose.prod.yml
├── .nginx/nginx.conf
└── docs/
```

## Схема в рантайме

```
Клиент
  │
  ▼
Nginx (prod)
  ├─ /api/v2/auth/* ──────────────► auth-server :8081
  └─ /api/v2/*      ──────────────► http-server :8080 (+ moderation :8181)
                                       │
                                       ├─► nsfw      :9090
                                       ├─► profanity :9191
                                       ├─► Postgres / Redis / S3
                                       ├─► RabbitMQ (асинхронная модерация медиа)
                                       └─► LibreTranslate (перевод в чатах)
```

Auth-server также ходит в **profanity** (имя/username при регистрации) и использует **Postgres + Redis + SMTP + S3** (удаление аватара при удалении аккаунта).

## Порты

| Сервис | Порт | Заметка |
|--------|------|---------|
| http-server | `8080` | Основной API |
| auth-server | `8081` | Auth API |
| http-server moderation | `8181` | Внутренний HTTP модерации (обычно не наружу) |
| nsfw | `9090` | Sidecar |
| profanity | `9191` | Sidecar |
| RabbitMQ | `5672` / UI `15672` | Очередь |
| LibreTranslate | `4512` → `5000` | Перевод |

## Общие зависимости

- **PostgreSQL** — пользователи, чаты, сообщения, модерация. У каждого процесса свой пул соединений (`DB_MAX_OPEN`, по умолчанию 16). Пул, выполнение запросов и миграции лежат в `http-service/share/postgres`. Доступ к таблицам остаётся в `storage/postgres/store` каждого сервера. Миграции запускает **только http-server**. Auth-server подключается к той же БД, но миграции **не** гоняет.
- **Redis** — сессии, коды подтверждения почты, лимиты, флаги email-confirm. У каждого процесса свой пул (`REDIS_MAX_OPEN`, по умолчанию 16) в `http-service/share/redis`. Команды по ключам остаются в `storage/redis` каждого сервера.
- **S3** — аватары / приватные медиа.
- **SMTP** — письма с кодом (auth-server).

## Заметки по окружению

- `TYPE=DEV` — локальный режим (CORS, geo отключён, пустые NSFW/PROFANITY могут пропускаться).
- `TYPE=PROD` — прод (geo для не-RU, ограниченный CORS).
- `NSFW_URL` / `PROFANITY_URL` — если пусто и `TYPE=DEV`, клиенты модерации пропускают проверки с warning.
- Auth и HTTP **обязаны** иметь одинаковые `SUPER_SECRET_KEY` / `IV`, иначе сессии не расшифруются.

## Proof of Work

Для маршрутов `/api/v2/auth/*`, `/api/v2/media/*` и `/api/v2/support/*` сервер возвращает `202` с полями `message.challenge` и `message.difficulty`, если требуется новое задание. Клиент повторяет запрос с исходной строкой в `Pow-Challenge` и ответом в `Pow-Nonce`. Суммарная длина значений этих заголовков ограничена 255 байтами.

Задание действует 60 секунд и погашается после первой успешной проверки. Реплики одного сервиса должны использовать общий Redis и одинаковую сложность. При ошибке Redis сервер возвращает `500`.

Сложность `POW_DDOS_DIFFICULTY` задаёт число начальных нулей в шестнадцатеричной записи SHA-256. Сервер читает её при запуске. Допустимы целые числа от 1 до 32, по умолчанию 1. При неверном значении сервер пишет предупреждение и использует 1. `POW_DDOS_SECRET` больше не нужен. Заголовок `X-Debug: 1` действует только при `TYPE=DEV`.

## Куда идти править

| Задача | Место |
|--------|-------|
| Auth-роуты / хендлеры | `http-service/auth-server` |
| Users / chats / media | `http-service/http-server` |
| Общий Postgres-пул / запросы / миграции | `http-service/share/postgres` |
| Общий пул Redis | `http-service/share/redis` |
| Пороги картинок | `nsfw-service` + env в compose |
| Языки / порог мата | `profanity-service` + env в compose |
| Публичный роутинг | `.nginx/nginx.conf` |
| CI / образы | `.github/workflows/*` |
| Старт Postgres / Redis / всего стека | [parmigiano-infra](https://github.com/parmigiano/parmigiano-infra) |

## Дальше читать

1. [Auth-сервер](auth-server.md)
2. [HTTP-сервер](http-server.md)
3. [NSFW](nsfw.md)
4. [Profanity](profanity.md)
