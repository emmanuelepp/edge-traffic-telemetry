#!/bin/sh
set -eu
cd "$(dirname "$0")"
umask 077

if [ -e .env ]; then
    echo "The passwords already exist, nothing to do"
    exit 0
fi

new_password() { openssl rand -hex 24; }
jetson_password=$(new_password)
telegraf_password=$(new_password)

printf 'jetson:%s\ntelegraf:%s\n' "$jetson_password" "$telegraf_password" > mosquitto/passwords
docker run --rm -v "$PWD/mosquitto:/config" eclipse-mosquitto:2 sh -c \
    'mosquitto_passwd -U /config/passwords && cd /config &&
     chown mosquitto:mosquitto passwords acl && chmod 700 acl'

cat > .env <<END
POSTGRES_PASSWORD=$(new_password)
TELEGRAF_DB_PASSWORD=$(new_password)
GRAFANA_DB_PASSWORD=$(new_password)
MQTT_TELEGRAF_PASSWORD=$telegraf_password
MQTT_JETSON_PASSWORD=$jetson_password
END
echo "Passwords saved in deploy/.env"
