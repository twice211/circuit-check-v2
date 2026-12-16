"""Self-contained Chinese HTML report for validated, offline receiver snapshots."""
from html import escape

LABELS = {"NORMAL": "夹具正常", "SUSPECT_OPEN": "疑似红路开路", "RETEST": "需复测",
          "ADC_ERROR": "采样失败", None: "原日志无此字段"}
EVENTS = {"START": "低压触发", "CLEAR": "低压解除", "ADC_FAIL": "采样中断",
          "ADC_RESUME": "采样恢复"}

STYLE = """
*{box-sizing:border-box}
body{margin:0;background:#f2f5f7;color:#132e42;font:15px/1.55 "Segoe UI","Microsoft YaHei",sans-serif;
font-variant-numeric:tabular-nums}
main{width:min(1100px,94%);margin:auto;padding:30px 0}
header,.row,.legend,.metrics,.meta,footer{display:flex;flex-wrap:wrap;align-items:center;gap:12px}
header,.row,footer{justify-content:space-between}
header{padding-bottom:18px}
h1,h2,p{margin:0}
h1{font-size:28px}h2{font-size:17px}
small,footer,.sub{font-size:13px;color:#536a7a}
.upper{font:bold 12px/1.6 ui-monospace,monospace;letter-spacing:1px;color:#006e65}
.tag{color:#76420c;background:#fff0d3;font-weight:600;padding:7px 12px;border-radius:6px}
.meta{background:#15384d;color:white;padding:13px 20px;border-radius:10px;justify-content:space-between}
.metrics{margin:14px 0}
article,section{border-radius:12px;border:1px solid #dae3e8;background:white;padding:17px 20px}
article{flex:1;min-width:180px;align-self:stretch}
article b{display:block;font:600 32px/1.4 ui-monospace,monospace;white-space:nowrap}
article b.alarm{font:650 22px/2 "Microsoft YaHei",sans-serif}
.red{color:#bd432d}.blue{color:#2157b3}.green{color:#067266}.muted{color:#536a7a}
section{margin-bottom:14px;break-inside:avoid}
.legend,.row{gap:16px}
svg{width:100%;display:block;margin:4px 0}
svg text{font:13px "Segoe UI",sans-serif;fill:#536a7a}
table{border-collapse:collapse;min-width:100%;font-size:14px;white-space:nowrap}
th,td{border-bottom:1px solid #e4ebef;text-align:right;padding:7px 4px}
th{font-weight:500;color:#536a7a}
th:first-child,td:first-child{text-align:left}
tbody tr:last-child td{border-bottom:none}
.scroll{overflow-x:auto;margin-top:6px}
footer{padding:0 4px;gap:4px}
@media(max-width:670px){
 main{padding:14px 0}article,section{padding:12px}.metrics{gap:6px}article{min-width:45%}
 article b{font-size:24px}article b.alarm{font-size:17px}
 header .tag{font-size:13px}.legend,.row,.meta{gap:7px}.meta{padding:10px;font-size:13px}
 h1{font-size:23px}.plot svg{margin:8px 0}
 .plot svg text{font-size:26px}.mid{display:none}
 .plot polyline{stroke-width:3.5}
 .recent thead{display:none}.recent tr{display:grid;grid-template-columns:repeat(3,1fr);gap:4px;
 padding:8px 0;border-bottom:1px solid #dce6ea}
 .recent td{border:none;text-align:left;padding:1px;font-size:13px}
 .recent td:before{display:block;color:#536a7a;font-size:11px;content:attr(data-name)}
 .recent td:last-child{grid-column:1/-1}.recent td:last-child:before{display:inline;margin-right:8px}
 .recent td:nth-child(6){grid-column:3;grid-row:1}
 .recent td:nth-child(1),.recent td:nth-child(2){grid-column:span 1}
 .recent td:nth-child(3){grid-column:1}
 .recent td:nth-child(4){grid-column:2}
 .recent td:nth-child(5){grid-column:3}
}
@media print{body{background:white}main{width:100%;padding:0}.meta{background:white;color:#132e42}
 section,article{padding:10px}.scroll{overflow:visible}*{print-color-adjust:exact}}
"""


def reading(mv):
    return "—" if mv is None else f"{mv / 1000:.3f}"


def plot(history):
    """Use actual elapsed time, no interpolation across failed measurements."""
    first = history[0]["elapsed_ms"]
    span = max(history[-1]["elapsed_ms"] - first, 1)
    valid_values = [f[k] for f in history if f["valid"] for k in ("pa4_mv", "pa5_mv", "delta_mv")]
    lo = min([0] + valid_values) // 1000
    hi = (max([1000] + valid_values) + 999) // 1000
    left, width, top, height = 89, 874, 15, 178

    def x(f):
        return left + width * (f["elapsed_ms"] - first) / span

    def y(mv):
        return top + height * (hi - mv / 1000) / (hi - lo)

    parts = ['<svg role="img" aria-label="PA5、PA4 和差值的电压时间图" viewBox="0 0 1010 238">']
    for voltage in range(lo, hi + 1):
        py = y(voltage * 1000)
        color = "#9aafbe" if voltage == 0 else "#e1e9ee"
        parts.append(f'<path stroke="{color}" d="M{left} {py}h{width}"/>'
                     f'<text x="77" y="{py+5}" text-anchor="end">{voltage} V</text>')
    for i in range(5 if len(history) > 1 else 1):
        anchor = "start" if i == 0 else "end" if i == 4 else "middle"
        group = "mid" if i % 2 else "end"
        parts.append(f'<text class="{group}" x="{left+i*width/4}" y="226" text-anchor="{anchor}">'
                     f'{(first+i*span/4)/1000:.3f} s</text>')
    for key, color in (("pa5_mv", "#bd432d"), ("pa4_mv", "#2157b3"), ("delta_mv", "#067266")):
        points = []
        for f in history + [None]:
            if f is not None and f["valid"]:
                points.append((x(f), y(f[key])))
            elif points:
                xy = " ".join(f"{a:.2f},{b:.2f}" for a, b in points)
                parts.append(f'<polyline points="{xy}" fill="none" stroke="{color}" stroke-width="2"/>')
                a, b = points[-1]
                parts.append(f'<circle cx="{a:.2f}" cy="{b:.2f}" r="3" fill="{color}"/>')
                points.clear()
    return "".join(parts) + "</svg>"


def render(data):
    f = data["latest"]
    origin = escape(data["origin_label"])
    history = data["history"]
    n = data["confirm"]
    events = "".join(f'<tr><td>{EVENTS[e["event"]]}</td><td>#{e["seq"]}</td>'
                     f'<td>{e["elapsed_ms"]/1000:.3f} s</td><td>{reading(e["pa5_mv"])}</td></tr>'
                     for e in reversed(data["events"]))
    if not events:
        events = '<tr><td colspan="4">本段未出现告警状态变化。</td></tr>'
    rows = "".join(f'<tr><td data-name="帧序号">#{r["seq"]}</td>'
                   f'<td data-name="相对时间">{r["elapsed_ms"]/1000:.3f} s</td>'
                   f'<td data-name="PA5 / V">{reading(r["pa5_mv"])}</td>'
                   f'<td data-name="PA4 / V">{reading(r["pa4_mv"])}</td>'
                   f'<td data-name="差值 / V">{reading(r["delta_mv"])}</td>'
                   f'<td data-name="ADC">{r["adc_status"]}</td>'
                   f'<td data-name="固件判定">{LABELS[r["alarm"]]}</td></tr>'
                   for r in reversed(history[-8:]))
    status = "低压告警中" if data["low_active"] else "当前无低压告警"
    color = "red" if data["low_active"] else "green"
    state = f'连续确认 {data["pending"]} / {n} 帧'
    if not f["valid"]:
        status, color = "采样失败", "red"
        state = "原低压告警未解除" if data["low_active"] else "本帧不能判断电压"
    elif data["pending"]:
        status = "解除确认中" if data["low_active"] else "低压确认中"
        color = "red"
    else:
        state = f'触发和解除均需连续 {n} 帧'
    identity = escape(f["device_id"] or "旧版 CSV · 未记录设备号")
    version = escape(f["firmware_version"] or "未记录")
    return f"""<!doctype html>
<html lang="zh-CN"><head><meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; style-src 'unsafe-inline'; base-uri 'none'; form-action 'none'">
<title>电路智检 | {origin} | #{f['seq']}</title><style>{STYLE}</style></head>
<body><main>
<header><div><div class="upper">CIRCUITCHECK V2.0 / OFFLINE</div>
<h1>双表笔电压记录</h1></div><div class="tag">{origin}<br>离线报告，非实时上云</div></header>
<div class="meta"><span>{identity}</span><span>末帧 #{f["seq"]}</span>
<span>{data["frames"]} 帧 · {data["elapsed_ms"]/1000:.3f} s</span>
<span>采样失败 {data["errors"]} 帧</span><span>参考设定 {reading(f["vref_mv"])} V</span></div>
<div class="metrics">
<article><span class="red">红笔 · PA5</span><b>{reading(f["pa5_mv"])} <small>V</small></b><small>相对 GND</small></article>
<article><span class="blue">黑笔 · PA4</span><b>{reading(f["pa4_mv"])} <small>V</small></b><small>相对 GND</small></article>
<article><span class="green">差值 · PA5 − PA4</span><b>{reading(f["delta_mv"])} <small>V</small></b><small>保留方向符号</small></article>
<article><span>本地判定 · PA5</span><b class="alarm {color}">{status}</b><small>{state}</small></article>
</div>
<section>
<div class="row"><h2>电压趋势</h2><div class="legend">
<span class="red">● PA5</span><span class="blue">● PA4</span><span class="green">● 差值</span>
<span class="sub">最近 {len(history)} 帧</span></div></div>
<div class="plot scroll">{plot(history)}</div>
<p class="sub">横轴为距本段首帧的时间。采样失败时不补零、不连线。末帧固件判定：{LABELS[f["alarm"]]}。</p>
</section>
<section><div class="row"><h2>本地告警记录</h2>
<span class="sub">显示 {len(data["events"])} / {data["transitions"]} 条，最新在前</span></div>
<p class="sub">红笔 ≤ {data["low_mv"]} mV 触发，≥ {data["recover_mv"]} mV 解除，均需连续 {n} 帧。
此规则只提示低电压，不等同于固件的夹具开路判断。</p>
<div class="scroll"><table><thead><tr><th>事件</th><th>帧序号</th><th>相对时间</th><th>PA5 / V</th></tr></thead>
<tbody>{events}</tbody></table></div></section>
<section><div class="row"><h2>末段采样明细</h2><span class="sub">记录时间基准：设备上电计时，末帧 {f["tick_ms"]} ms</span></div>
<div class="scroll recent"><table><thead><tr><th>帧序号</th><th>相对时间</th><th>PA5 / V</th>
<th>PA4 / V</th><th>差值 / V</th><th>ADC</th><th>固件判定</th></tr></thead><tbody>{rows}</tbody></table></div>
</section>
<footer><span>固件标记：{version} · {f["mode"]} · {f["source"]}</span>
<span>来源字段只标识采样路径，不证明是真实硬件或平台记录。</span></footer>
</main></body></html>"""
