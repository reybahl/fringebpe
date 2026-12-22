-- DuckDB. Medians cover different inputs. An engine with mismatched IDs
-- cannot earn a speedup for the affected workload. Raw failures stay in the CSV.
CREATE OR REPLACE TEMP TABLE bench AS
SELECT *, ns/reps AS per_call, bytes*1000*reps/NULLIF(ns,0) AS mb_s
FROM read_csv('throughput.csv', header=true);

COPY (
    SELECT model, corpus, mode, engine, count(*) AS samples,
           count(error) AS failures,
           CASE WHEN count(error)=0 THEN round(median(mb_s),3) END AS median_mbs,
           CASE WHEN count(error)=0 THEN round(median(per_call)/1000,4) END AS median_us,
           CASE WHEN count(error)=0 THEN round(quantile_cont(per_call,0.95)/1000,4) END AS p95_us
    FROM bench
    GROUP BY ALL ORDER BY model, corpus, mode, engine
) TO 'rates.csv' (HEADER);

COPY (
    WITH pairs AS (
        SELECT a.model,a.corpus,a.mode,a.engine,b.engine AS against,
               b.per_call/NULLIF(a.per_call,0) AS ratio,
               a.error IS NULL AND b.error IS NULL AS ok
        FROM bench a JOIN bench b USING (model,corpus,sample,trial,mode,bytes,tokens)
        WHERE a.engine IN ('native','wasm') AND a.engine!=b.engine
    )
    SELECT model,corpus,mode,engine,against,count(*) AS pairs, countif(NOT ok) AS failures,
           CASE WHEN bool_and(ok) THEN round(quantile_cont(ratio,0.25),4) END AS q1,
           CASE WHEN bool_and(ok) THEN round(median(ratio),4) END AS median_ratio,
           CASE WHEN bool_and(ok) THEN round(quantile_cont(ratio,0.75),4) END AS q3,
           CASE WHEN bool_and(ok) THEN countif(ratio>1) END AS wins
    FROM pairs GROUP BY ALL ORDER BY model,corpus,mode,engine,against
) TO 'ratios.csv' (HEADER);
