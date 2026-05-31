# Valkey-Inspired In-Memory Database

Локальная in-memory key-value база данных на C++ с текстовым CLI, вдохновленная подмножеством команд Valkey/Redis.

## Что реализовано

- String-команды: `SET`, `GET`, `STRLEN`, `APPEND`, `EXPIRE`, `TTL`.
- List-команды: `LPUSH`, `RPUSH`, `LPOP`, `RPOP`, `LLEN`, `LRANGE`, `LINDEX`, `LSET`, `LINSERT`.
- Set-команды: `SADD`, `SREM`, `SISMEMBER`, `SMEMBERS`, `SCARD`, `SUNION`, `SINTER`, `SDIFF`, `SMOVE`.
- Geo-команды: `GEOADD`, `GEOPOS`, `GEODIST`, `GEOSEARCH`, `GEOSEARCHSTORE`.
- Общие команды: `TYPE`, `DEL`, `EXISTS`, `KEYS`, `FLUSHDB`, `CONFIG`, `DBSIZE`, `MEMORY USAGE`.
- TTL, glob-поиск ключей и ограничение памяти через `maxmemory`.
- Интерактивный CLI с продолжением работы после ошибок.
- Unit-тесты по парсерам, типам данных, dispatch, TTL, memory-limit и geo.
- Acceptance-скрипты для end-to-end проверки CLI.

## Технические акценты

Проект показывает архитектуру небольшого storage engine: разделение команд по типам данных, variant-based модель значений, оценка памяти, истечение ключей по времени, RESP-like ответы и георасчет через формулу haversine.

## Структура

- `include/valkey/` - публичный интерфейс базы, парсинга и reply-формата.
- `src/` - реализация команд, хранения, TTL, памяти, geo и CLI.
- `tests/` - GoogleTest-набор по подсистемам.
- `acceptance/` - shell-сценарии для приемочной проверки и быстрого benchmark.

## Сборка

```bash
cmake -S . -B build
cmake --build build
```

## Запуск

```bash
./build/valkey
./build/valkey --maxmemory 64mb
```

Пример интерактивной сессии:

```text
SET city pskov
GET city
LPUSH queue a b c
LRANGE queue 0 -1
EXIT
```

## Тесты

```bash
ctest --test-dir build --output-on-failure
```

Acceptance checks:

```bash
./acceptance/run_acceptance.sh
```
