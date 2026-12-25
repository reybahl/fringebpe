CREATE OR REPLACE TEMP TABLE updates AS SELECT * FROM read_csv('append.csv',header=true);
COPY (
    WITH times AS (
        SELECT a.model,a.target,a.engine,a.ns/1000 AS micros,
               b.ns/a.ns AS relative_to_recount, c.ns/a.ns AS relative_to_gpt
        FROM updates a JOIN updates b USING(model,target,step,total,delta,engine)
        JOIN updates c USING(model,target,step,total,delta)
        WHERE a.mode='append' AND b.mode='recount' AND c.mode='append' AND c.engine='gpt-tokenizer'
    )
    SELECT model,target,engine,count(*) AS steps, round(median(micros),3) AS median_us,
           round(quantile_cont(micros,0.95),3) AS p95_us,
           round(median(relative_to_recount),3) AS vs_full_count,
           round(median(relative_to_gpt),3) AS vs_gpt_append
    FROM times GROUP BY ALL ORDER BY model,target,engine
) TO 'increments.csv' (HEADER);
