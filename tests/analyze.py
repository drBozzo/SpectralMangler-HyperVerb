#!/usr/bin/env python3
"""Analisi dei risultati di plugbench -> tabelle (Markdown + LaTeX) e figure (PDF + PNG).

Uso:  python3 analyze.py [cartella_results]
Richiede: pandas, matplotlib, tabulate  (pip3 install pandas matplotlib tabulate)
Output in results/report/:
  summary.md / summary.tex        riepilogo per plugin e piattaforma (48 kHz, 512 campioni)
  latency.md / latency.tex        latenza riportata e misurata per modalita' Latency
  memory.md / memory.tex          RAM per formato / ordine
  fig_modes_<plugin>.pdf          carico DSP per valore di ogni asse (boxplot)
  fig_sweep_<plugin>.pdf          carico DSP vs block size per sample rate
  fig_heatmap_<plugin>.pdf        Input x Output (se presenti)
  fig_platforms.pdf               confronto tra piattaforme (se piu' di una)
"""
import glob
import os
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import pandas as pd

ROOT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "results")
OUT = os.path.join(ROOT, "report")
os.makedirs(OUT, exist_ok=True)
plt.rcParams.update({"font.size": 9, "figure.dpi": 150, "savefig.bbox": "tight", "axes.grid": True, "grid.alpha": 0.3})


def load(kind):
    frames = []
    for f in glob.glob(os.path.join(ROOT, "*", f"*_{kind}.csv")):
        if os.path.getsize(f) == 0:
            continue
        d = pd.read_csv(f)
        if d.empty:
            continue
        d["platform"] = d["os"] + "-" + d["arch"]
        cfg = d["config"].fillna("").apply(lambda s: dict(kv.split("=", 1) for kv in s.split(";") if "=" in kv))
        c = pd.DataFrame(list(cfg), index=d.index)
        for k in c.columns:
            n = pd.to_numeric(c[k], errors="coerce")
            c[k] = n if n.notna().all() else c[k]
        d = pd.concat([d, c], axis=1)
        frames.append(d)
    return pd.concat(frames, ignore_index=True) if frames else pd.DataFrame()


def axes_of(d):
    keys = set()
    for s in d["config"].fillna(""):
        keys.update(kv.split("=", 1)[0] for kv in s.split(";") if "=" in kv)
    return [k for k in keys if k in d.columns]


def save(fig, name):
    for ext in ("pdf", "png"):
        fig.savefig(os.path.join(OUT, f"{name}.{ext}"))
    plt.close(fig)


def write_table(df, name, caption):
    with open(os.path.join(OUT, f"{name}.md"), "w") as f:
        f.write(df.to_markdown(index=False, floatfmt=".2f") + "\n")
    with open(os.path.join(OUT, f"{name}.tex"), "w") as f:
        f.write(df.to_latex(index=False, float_format="%.2f", caption=caption, label=f"tab:{name}",
                            escape=True, column_format="l" * len(df.columns)))


grid, sweep, memd = load("grid"), load("sweep"), load("mem")
if grid.empty and sweep.empty:
    sys.exit(f"nessun risultato in {ROOT}")
safe = lambda s: s.replace(" ", "_").replace("/", "_")

# ---------------- riepilogo ----------------
if not grid.empty:
    rows = []
    for (plat, plug), d in grid.groupby(["platform", "plugin"]):
        rows.append({
            "platform": plat, "plugin": plug, "configs": len(d),
            "DSP med %": d.dsp_load_pct.median(), "DSP max %": d.dsp_load_pct.max(),
            "DSP p99 max %": d.dsp_load_p99_pct.max(), "CPU tot max %": d.cpu_total_pct.max(),
            "overrun max %": d.overruns_pct.max(),
            "lat min smp": d.reported_latency_end.min(), "lat max smp": d.reported_latency_end.max(),
        })
    write_table(pd.DataFrame(rows), "summary", "Performance summary at 48 kHz, 512-sample blocks.")

    # ---------------- latenza ----------------
    if "Latency" in grid.columns:
        g = grid.dropna(subset=["Latency"])
        neutral = g[g.preset.isin(["dry", "default"])] if g.preset.isin(["dry", "default"]).any() else g
        lat = neutral.groupby(["platform", "plugin", "Latency"]).agg(
            reported=("reported_latency_end", "median"),
            measured_peak=("measured_latency_peak", "median"),
            measured_onset=("measured_latency_onset", "median")).reset_index()
        lat["reported ms @48k"] = lat.reported / 48.0
        write_table(lat, "latency", "Reported and measured latency (samples) per latency mode.")

    # ---------------- figure per asse ----------------
    for (plat, plug), d in grid.groupby(["platform", "plugin"]):
        ax_names = [a for a in axes_of(d) if d[a].nunique() > 1]
        extra = ["preset"] if d.preset.nunique() > 1 else []
        cols = ax_names + extra
        if not cols:
            continue
        fig, axs = plt.subplots(1, len(cols), figsize=(3.0 * len(cols), 2.6), squeeze=False)
        for a, c in zip(axs[0], cols):
            vals = sorted(d[c].dropna().unique())
            a.boxplot([d[d[c] == v].dsp_load_pct for v in vals], tick_labels=[str(v) for v in vals], showfliers=False)
            a.set_title(c); a.set_ylabel("DSP load (%)" if a is axs[0][0] else "")
            a.tick_params(axis="x", labelrotation=45)
        fig.suptitle(f"{plug} ({plat}) - 48 kHz, 512 samples")
        save(fig, f"fig_modes_{safe(plug)}_{plat}")

        ins = next((k for k in ("Input",) if k in d.columns), None)
        outs = next((k for k in ("Output Format", "Output") if k in d.columns), None)
        if ins and outs and d[ins].nunique() > 1 and d[outs].nunique() > 1:
            sub = d[d.preset == "full"] if (d.preset == "full").any() else d
            h = sub.pivot_table(index=ins, columns=outs, values="dsp_load_pct", aggfunc="median")
            fig, a = plt.subplots(figsize=(4.2, 3.4))
            im = a.imshow(h.values, origin="lower", cmap="viridis", aspect="auto")
            a.set_xticks(range(len(h.columns)), [str(c) for c in h.columns])
            a.set_yticks(range(len(h.index)), [str(i) for i in h.index])
            a.set_xlabel(outs); a.set_ylabel(ins)
            fig.colorbar(im, label="median DSP load (%)")
            a.set_title(f"{plug} ({plat})")
            save(fig, f"fig_heatmap_{safe(plug)}_{plat}")

# ---------------- memoria (un processo per configurazione) ----------------
if not memd.empty:
    rows = []
    for (plat, plug), d in memd.groupby(["platform", "plugin"]):
        rows.append({"platform": plat, "plugin": plug, "configs": len(d),
                     "RAM activate min MB": d.ram_activate_mb.min(), "RAM activate max MB": d.ram_activate_mb.max(),
                     "RAM run min MB": d.ram_run_mb.min(), "RAM run max MB": d.ram_run_mb.max()})
    write_table(pd.DataFrame(rows), "memory", "Memory added by one plugin instance (physical footprint), one process per configuration.")

# ---------------- sweep sample rate / block ----------------
if not sweep.empty:
    for (plat, plug), d in sweep.groupby(["platform", "plugin"]):
        fig, axs = plt.subplots(1, 2, figsize=(7, 2.8))
        for sr, s in d.groupby("sr"):
            m = s.groupby("block").agg(load=("dsp_load_pct", "max"), cpu=("cpu_total_pct", "max"))
            axs[0].plot(m.index, m.load, marker="o", label=f"{sr / 1000:g} kHz")
            axs[1].plot(m.index, m.cpu, marker="o", label=f"{sr / 1000:g} kHz")
        for a, t in zip(axs, ("worst-case DSP load (%)", "total CPU, all threads (%)")):
            a.set_xscale("log", base=2); a.set_xlabel("block size (samples)"); a.set_ylabel(t)
        axs[0].legend()
        fig.suptitle(f"{plug} ({plat})")
        save(fig, f"fig_sweep_{safe(plug)}_{plat}")

# ---------------- confronto piattaforme ----------------
if not grid.empty and grid.platform.nunique() > 1:
    p = grid.pivot_table(index="plugin", columns="platform", values="dsp_load_pct", aggfunc="max")
    ax = p.plot.bar(figsize=(7, 3)); ax.set_ylabel("worst-case DSP load (%)"); ax.set_xlabel("")
    save(ax.figure, "fig_platforms")

print(f"Report in {OUT}")
