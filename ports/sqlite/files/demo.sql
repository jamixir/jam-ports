.mode box
SELECT sqlite_version() AS version, datetime('now') AS now;

CREATE TABLE planet (name TEXT PRIMARY KEY, kind TEXT, moons INTEGER, year REAL);
INSERT INTO planet VALUES
  ('Mercury', 'rock', 0, 0.24), ('Venus', 'rock', 0, 0.62), ('Earth', 'rock', 1, 1), ('Mars', 'rock', 2, 1.88),
  ('Jupiter', 'gas', 95, 11.86), ('Saturn', 'gas', 146, 29.45), ('Uranus', 'ice', 28, 84.02), ('Neptune', 'ice', 16, 164.8);
SELECT kind, count(*) AS planets, sum(moons) AS moons, round(avg(year), 2) AS "average year" FROM planet GROUP BY kind;

CREATE TABLE visit (id INTEGER PRIMARY KEY, planet TEXT REFERENCES planet, day INTEGER);
WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n WHERE i < 5000)
  INSERT INTO visit (planet, day) SELECT (SELECT name FROM planet WHERE rowid = i * 7 % 8 + 1), i * 31 % 365 FROM n;
CREATE INDEX visit_day ON visit (day);
SELECT planet, count(*) AS visits, min(day) AS first, max(day) AS last
  FROM visit WHERE day BETWEEN 100 AND 200 GROUP BY planet ORDER BY visits DESC, planet LIMIT 5;
PRAGMA integrity_check;
