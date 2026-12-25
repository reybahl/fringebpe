-- Run in the directory containing one machine's raw CSVs with DuckDB.
-- Match trials before taking ratios. Missing comparisons remain visible as
-- reduced pair counts. Each session contributes one median, regardless of size.
CREATE OR REPLACE TEMP VIEW timings AS
SELECT 'native' AS api, model, corpus, sample, trial, engine, bytes, tokens, wall_ns::DOUBLE AS ns, true AS exact
FROM read_csv('native.csv')
UNION ALL
SELECT 'python' AS api, model, corpus, sample, 0 AS trial, engine, bytes, tokens,
       CASE WHEN exact=1 THEN wall_ns / reps END AS ns, exact=1 AS exact
FROM read_csv('python.csv');

CREATE OR REPLACE TEMP VIEW paired AS
WITH comparators AS (SELECT DISTINCT api,engine FROM timings WHERE engine<>'fringebpe')
SELECT a.api, a.model, a.corpus, a.sample, a.trial, c.engine AS against,
       a.bytes * 1000 / NULLIF(a.ns,0) AS fringe,
       b.bytes * 1000 / NULLIF(b.ns,0) AS reference,
       b.ns / NULLIF(a.ns,0) AS speedup,
       coalesce(a.exact AND b.exact AND a.ns>0 AND b.ns>0,false) AS ok
FROM timings a JOIN comparators c ON a.api=c.api
LEFT JOIN timings b ON a.api=b.api AND a.model=b.model AND a.corpus=b.corpus
    AND a.sample=b.sample AND a.trial=b.trial AND a.bytes=b.bytes AND a.tokens=b.tokens
    AND b.engine=c.engine
WHERE a.engine='fringebpe';

COPY (
    SELECT api, model, corpus, against, count(*) AS pairs,countif(NOT ok) AS failures,
        round(median(fringe),2) AS fringe_mbs,
        CASE WHEN bool_and(ok) THEN round(median(reference),2) END AS reference_mbs,
        CASE WHEN bool_and(ok) THEN round(quantile_cont(speedup,0.25),4) END AS q1,
        CASE WHEN bool_and(ok) THEN round(median(speedup),4) END AS median_ratio,
        CASE WHEN bool_and(ok) THEN round(quantile_cont(speedup,0.75),4) END AS q3,
        CASE WHEN bool_and(ok) THEN countif(speedup>1) END AS wins
    FROM paired WHERE corpus IN ('agent','code','pile','crawl')
    GROUP BY ALL ORDER BY api,model,corpus,against
) TO 'throughput.csv' (HEADER);

COPY (
    WITH sessions AS (
        SELECT model,sample,CASE WHEN bool_and(ok) AND count(*)=6 THEN median(speedup) END AS ratio
        FROM paired WHERE corpus='session' GROUP BY model,sample
    )
    SELECT model, count(*) AS histories,countif(ratio IS NULL) AS failures,
           CASE WHEN countif(ratio IS NULL)=0 THEN countif(ratio>1) END AS wins,
           CASE WHEN countif(ratio IS NULL)=0 THEN round(min(ratio),4) END AS slowest,
           CASE WHEN countif(ratio IS NULL)=0 THEN round(quantile_cont(ratio,0.25),4) END AS q1,
           CASE WHEN countif(ratio IS NULL)=0 THEN round(median(ratio),4) END AS median_ratio,
           CASE WHEN countif(ratio IS NULL)=0 THEN round(quantile_cont(ratio,0.75),4) END AS q3
    FROM sessions GROUP BY model ORDER BY model
) TO 'histories.csv' (HEADER);

COPY (
    SELECT model, substr(corpus,9)::INT AS target_bytes, engine, count(*) AS requests,
           countif(NOT exact OR ns IS NULL) AS failures,
           CASE WHEN bool_and(exact AND ns>0) THEN round(median(ns)/1000,4) END AS median_us,
           CASE WHEN bool_and(exact AND ns>0) THEN round(quantile_cont(ns,0.95)/1000,4) END AS p95_us
    FROM timings WHERE starts_with(corpus,'request_')
    GROUP BY ALL ORDER BY model,target_bytes,engine
) TO 'latency.csv' (HEADER);
