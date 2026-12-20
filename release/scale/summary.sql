-- Run in the directory containing one machine's raw CSVs with DuckDB.
-- Match trials before taking ratios. Missing comparisons remain visible as
-- reduced pair counts. Each session contributes one median, regardless of size.
CREATE OR REPLACE TEMP VIEW timings AS
SELECT 'native' AS api, model, corpus, sample, trial, engine, bytes, tokens, wall_ns::DOUBLE AS ns
FROM read_csv('native.csv')
UNION ALL
SELECT 'python' AS api, model, corpus, sample, 0 AS trial, engine, bytes, tokens, wall_ns / reps AS ns
FROM read_csv('python.csv') WHERE exact=1;

CREATE OR REPLACE TEMP VIEW paired AS
SELECT a.api, a.model, a.corpus, a.sample, a.trial, b.engine AS against,
       a.bytes * 1000 / a.ns AS fringe, a.bytes * 1000 / b.ns AS reference,
       b.ns / a.ns AS speedup
FROM timings a JOIN timings b USING (api, model, corpus, sample, trial, bytes, tokens)
WHERE a.engine='fringebpe' AND b.engine<>'fringebpe';

COPY (
    SELECT api, model, corpus, against, count(*) AS pairs,
        round(median(fringe),2) AS fringe_mbs, round(median(reference),2) AS reference_mbs,
        round(quantile_cont(speedup,0.25),4) AS q1, round(median(speedup),4) AS median_ratio,
        round(quantile_cont(speedup,0.75),4) AS q3, countif(speedup>1) AS wins
    FROM paired WHERE corpus IN ('agent','code','pile','crawl')
    GROUP BY ALL ORDER BY api,model,corpus,against
) TO 'throughput.csv' (HEADER);

COPY (
    WITH sessions AS (
        SELECT model,sample,median(speedup) AS ratio FROM paired WHERE corpus='session'
        GROUP BY model,sample HAVING count(*)=6
    )
    SELECT model, count(*) AS histories,countif(ratio>1) AS wins,
           round(min(ratio),4) AS slowest,round(quantile_cont(ratio,0.25),4) AS q1,
           round(median(ratio),4) AS median_ratio,round(quantile_cont(ratio,0.75),4) AS q3
    FROM sessions GROUP BY model ORDER BY model
) TO 'histories.csv' (HEADER);

COPY (
    SELECT model, substr(corpus,9)::INT AS target_bytes, engine, count(*) AS requests,
           round(median(ns)/1000,4) AS median_us, round(quantile_cont(ns,0.95)/1000,4) AS p95_us
    FROM timings WHERE starts_with(corpus,'request_')
    GROUP BY ALL ORDER BY model,target_bytes,engine
) TO 'latency.csv' (HEADER);

COPY (
    SELECT api,model,engine,count(*) AS processes, round(median(load_ns)/1e6,4) AS load_ms,
           round(median(first_ns)/1e6,4) AS first_ms,
           round(median(load_ns+first_ns)/1e6,4) AS total_ms,
           round(median(first_peak_kib)/1024,2) AS first_mib,
           round(median(large_peak_kib)/1024,2) AS large_mib
    FROM read_csv('cold.csv') GROUP BY ALL ORDER BY api,model,engine
) TO 'startup.csv' (HEADER);
