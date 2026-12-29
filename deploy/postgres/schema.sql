\getenv telegraf_password TELEGRAF_DB_PASSWORD
\getenv grafana_password GRAFANA_DB_PASSWORD

CREATE TABLE vehicles (
    id text PRIMARY KEY,
    time timestamptz NOT NULL,
    type text NOT NULL,
    color text,
    speed_mph double precision
);

CREATE INDEX vehicles_time ON vehicles (time);

CREATE FUNCTION skip_repeated_vehicle() RETURNS trigger LANGUAGE plpgsql AS $$
BEGIN
    IF EXISTS (SELECT FROM vehicles WHERE id = NEW.id) THEN
        RETURN NULL;
    END IF;
    RETURN NEW;
END
$$;

CREATE TRIGGER skip_repeated_vehicle BEFORE INSERT ON vehicles
    FOR EACH ROW EXECUTE FUNCTION skip_repeated_vehicle();

CREATE ROLE telegraf LOGIN PASSWORD :'telegraf_password';
GRANT SELECT, INSERT ON vehicles TO telegraf;

CREATE ROLE grafana LOGIN PASSWORD :'grafana_password';
GRANT SELECT ON vehicles TO grafana;
