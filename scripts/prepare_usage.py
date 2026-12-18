# SPDX-License-Identifier: MIT
"""Prepare board-specific installation metadata from verified packages and native frames."""
import argparse
import base64
import hashlib
import io
import json
import re
import shutil
from pathlib import Path

from PIL import Image
from app_contract import load_base_profile
from board_inputs import pin_sets
from verify import image_layout

ROOT = Path(__file__).resolve().parents[1]
LOCALE = "zh-CN"


def sha(data):
    return hashlib.sha256(data).hexdigest()


def read(path):
    return json.loads(path.read_text(encoding="utf-8"))


def guide(profile, layout, source):
    pins = set(pin_sets(source, profile))
    if len(pins) != 1:
        raise ValueError("This board requires per-variant controls")
    primary, up, down, back, boot, alias = pins.pop()
    if layout & 7 != (up >= 0) + 2 * (down >= 0) + 4 * (back >= 0):
        raise ValueError("Input layout differs from the compiled application")
    touch, circular, optional = (bool(layout & mask) for mask in (8, 16, 32))
    cellular = bool(re.search(r"\.open_cellular\s*=\s*\w+", source))
    separate = up >= 0 and down >= 0 and boot not in (up, down)
    single = up < 0 and down < 0 and back < 0
    if circular != profile["display_profile"].get("round", False):
        raise ValueError("Display shape differs from the compiled application")
    controls = {}
    if touch:
        controls["触屏"] = "点「照料」打开菜单，点选项目，底部可翻页或返回。"
    if separate:
        controls["确认键"] = "短按投喂或执行所选项目。"
        controls["上下键"] = "上看环境，下换玩具。同时按住 0.8 秒进出照料菜单。长按单键调音量，在菜单中连续滚动。"
        adjust = "用上下键调整，确认键进入下一项或完成。"
    elif back >= 0:
        controls["返回键"] = "短按打开或退出照料菜单。"
        controls["确认键和下键"] = "确认键投喂或执行，下键换玩具或选择下一项。"
        adjust = "下键调整，确认键进入下一项或完成。"
    elif single and (not touch or optional):
        controls["单键操作" if not touch else "无触控时"] = "短按投喂，双击进入照料。菜单短按换项，双击确认，三击返回。"
        controls["配网页"] = "单键短按开启热点，双击返回。"
        adjust = "短按调整，双击进入下一项或完成，三击取消。"
    else:
        controls["确认键"] = "短按投喂或确认，鱼缸内双击打开照料菜单。"
        if down >= 0:
            controls["下键"] = "短按换玩具或选择下一项。"
        if up >= 0:
            controls["上键"] = "短按查看环境或选择上一项。"
        adjust = ""
    if touch:
        adjust = "点减号、加号和中间按钮。" + ("无触控时" + adjust if optional else "")
    if boot == primary:
        label = "主、副 BOOT" if alias >= 0 else "BOOT"
    else:
        label = "BOOT（" + ("下键" if boot == down else "上键" if boot == up else "返回键") + "）"
    if not single or touch:
        when = "触屏可用时，" if single and optional else ""
        controls["返回上一级"] = when + "在菜单和子页面双击同一个 BOOT。单击会等约 0.35 秒。" + ("" if circular else "校准中返回可取消修改。")
    if down >= 0 and down != boot and not separate:
        controls["列表滚动"] = "按下键换项，按住连续滚动。"
    controls[label] = "按满 3 秒松开只重启。按满 0.8 秒但不足 3 秒松开会取消操作。"
    if len(controls) > 16:
        raise ValueError("Too many controls for the installation guide")
    for key, text in controls.items():
        if not 1 <= len(key.encode("utf-8")) <= 32 or not 1 <= len(text.encode("utf-8")) <= 128:
            raise ValueError(f"Control {key!r} exceeds the Hub UTF-8 byte limits")
    steps = [
        "首次开缸有 6 尾鱼，包含蝠鲼和水母。升级保留原阵容。不同鱼种各有偏好，同种鱼也有自己的性格。爱结伴的鱼常并游，好奇的鱼更爱追玩具，胆小的鱼受惊后会躲进草丛。成鱼的捕食意愿、潜伏时间和追击力度各不相同。鱼谱中的倾向会随季节、光照和饥饱变化。移动水草和假山后，可以观察鱼在哪里巡守、躲藏。投喂后观察谁吃到了食物，两餐至少间隔 90 秒。主缸鱼和卵合计最多 8 个。体况好、爱结伴的成鱼更容易配对。照料菜单的「玩具开关」可以收起玩具，重新打开会放回原来的玩具。",
        "「自动照料」默认开启，约每 4 分钟巡视一次，离线也能工作。严重饥饿、缺氧、异常缸温或重度污染会提前处理。想自己照看时可在照料菜单关闭。",
        "从「生态养护」选择「和平共处」接入 8 尾小鱼。用「喂小鱼群」单独投放细粮。「追逐嬉戏」只追不吃。「暂养小鱼群」会暂停成长和孵化计时。鱼会交替摆尾、滑行和悬停。追逐玩具、抢食和受惊时会加速，靠近目标时减速。自然捕食时，成鱼会潜伏、伏击，再追赶逃开的小鱼。小鱼会先向外躲闪，再游向水草或假山洞。",
        "再次确认「自然捕食」后，主缸成鱼（含手绘鱼）每秒独立判断。只要饱食度未满就有机会，越饿越容易追捕。多尾可同时追不同的小鱼，追累了会放弃。主缸鱼和卵都安全。捕食成功补充最多 25 点饱食度，自动照料按需少喂。幼鱼逃脱的基础概率前 20 个成长分钟为 80%，之后到成年前为 50%。小鱼群越饱，越容易逃脱。每次捕获后乐队会用铜管和鼓点送别约 8 秒。在「生态养护」关闭「捕食送别」会停止送别画面和哀乐，并清空待播送别。重新开启从下次捕获生效。",
        "小鱼群连卵最多 12 个。光照、食物、水质和空间合适时，两尾亲鱼至少间隔 30 分钟产一簇 2～4 枚卵。小鱼会不时回访育苗洞，每次 1～3 尾，轮流进洞停留 2～4 秒后归队。遇到追捕也能躲进洞里，大鱼进不去。洞内另有一对亲鱼，最多留一簇 4 枚备用卵。水质适宜、没有在孵的卵且空出 4 个位置时可以「投放鱼卵」。自然捕食时，剩余不超过 4 尾且无卵时，有备用卵就会自动投放。两种方式共用一簇，水质适宜时再等 30 分钟备好。水质适宜时同一簇约 10 分钟一起出壳，吃饱后再成长约 60 分钟即可繁殖。亲鱼不足时也可在出壳后选择「补回亲鱼」。",
        "剩饵和排泄物落底后可用「吸底清污」。在「生态养护」选分区擦壁、吸底、捞叶、修剪或补种，也能增氧、调温、清洗滤棉和换水。"
        "在这里还可以切换口粮、种苗，选择鱼送去休养或接回。休养池最多住 4 尾，主缸至少留 2 尾。满缸时接回或换入画作，请核对将换出的原住鱼编号再确认。留出空位，繁殖可补齐薄荷和紫背。开启「空缸补种」后，自动照料会在白天光照适宜时给空景补种丝草。",
        "在「照料菜单」开启「外部音乐起舞」，在「环境与鱼群」确认麦克风就绪，播放节拍清晰或有连续旋律的音乐。识别后乐队自动登台，喇叭暂停播放。安静约 2 秒后退场。未识别时，请将音箱靠近麦克风再试。",
    ]
    if separate:
        steps.append("在「鱼缸声音」切换静音，回到鱼缸后长按独立的上下键调音量。")
    else:
        steps.append("在「鱼缸声音」切换音量，0 档静音。")
    if not circular:
        steps.append("用分光棱镜时打开「棱镜校准」。从正面看，天空在上、水草在下。选择 25.4 mm 或 30 mm，两套设置独立保存。选择方向，在 200～240 像素之间调到看得全四角的最大画幅，再微调位置。" + adjust)
    if cellular:
        steps.append("插入已入网的 SIM 更新天气。要修改地点，在「手机配网」开启热点，扫码或输入屏幕密码连接 ReefBand。若配网页未自动弹出，请打开 http://192.168.4.1/ 。蜂窝连接和配网热点均不提供局域网互动页。")
    else:
        steps += [
            "可沿用启动器共享的 Wi-Fi，或打开「手机配网」并开启热点。用手机扫码或输入屏幕密码连接 ReefBand，在配网页设置 2.4 GHz Wi-Fi 和天气地点。若页面未自动弹出，请打开 http://192.168.4.1/ 。",
            "关闭配网热点，手机或电脑与设备连到同一局域网。在「局域网互动」扫码即可进入鱼缸。手动访问屏幕地址时，保留端口 8080，再输入六位互动码。二维码含互动码，请勿分享。多个浏览器共用同一缸鱼。轻点水面投喂，第一份落在点选位置附近，其余鱼食分散落下。选择「敲缸」后轻点鱼群中间，小鱼会散开再聚拢。在「一起玩」也可以开关玩具。关掉玩具后，鱼仍会追逐漂浮文字。",
        ]
    steps[1] += ("在「照料菜单 → 鱼缸皮肤」切换经典和赛博。赛博皮肤让游动生物显示大 10%，乐队和文字大小不变。"
                 "十个品种各有四档体型。在「生态养护」选择「放入蝠鲼」或「放入水母」。满缸时先在「生态养护」选一尾主缸鱼，再选要放入的品种，核对休养编号后再次确认。")
    if not cellular:
        steps[1] += "网页「鱼缸」也能切换皮肤。在「鱼谱 → 新伙伴」放入蝠鲼或水母。满缸时选一尾鱼去休养，确认后换入。所有已连接的页面会同步。"
    creative = "" if cellular else "画作和文字优先保存。"
    steps.append("开机显示「存档不可用」时请稍候，读档成功后会自动进入鱼缸。平时每 15 分钟自动保存。手动照料完成或设置变化后合并写入，距上次成功写入满 5 秒即可保存。"
                 + creative + "BOOT 重启不额外存档，未保存的变化可能丢失。关机期间养成暂停。升级前请备份旧档。回退旧版时要同时恢复旧档。")
    if not 1 <= len(steps) <= 12 or any(not step or len(step.encode()) > 800 for step in steps):
        raise ValueError("Installation steps exceed the Hub limits")
    display = "240×240 " + ("圆屏" if circular else "方屏") + "。主缸热带鱼转身时能看到正脸和两侧胸鳍。打开照料菜单可以查看「环境与鱼群」和调整自动照料。"
    usage = dict(schema_version=1, board=profile["name"], display={LOCALE: display},
                 steps={LOCALE: steps}, controls=controls)
    if not cellular:
        groups = [
            ("网页工坊", [
                "手绘鱼的成鱼宽度可选 34、39、42、45、50、54 像素。手写字宽度可选 38、43、47、50、55、60 像素。输入文字可选小、中、大三档。",
                "最多保存 4 幅手绘鱼，每幅最多 96 个点。手绘鱼会进食、成长、繁殖。满缸时先存入鱼谱。",
                "每条文字最多 6 个字符，最多放 3 条。文字会摆动，鱼会追着玩。文字不长大、不进食、不繁殖。",
            ]),
            ("观察与养成", [
                "可在全景、悬浮花园和单鱼跟随之间切换。在鱼谱查看每尾鱼的成长、进食、繁育、休养和回缸记录。休养能恢复健康、减轻压力。暂时换出的鱼和收回的手绘鱼可在对应作品下打开日记，点「保存这份日记」下载当前记录。",
                "多人整理时，遇到状态变化请核对最新鱼谱。网络中断后先看作品是否已加入。同一标签页可保留最近 8 项未收到回执的创作请求。照料页显示保存状态。",
                "「照料 → 声音」可关闭「外部音乐起舞」，让点歌不受周围音乐打断。敲缸和捕食送别仍可用。点歌断线可在原标签页重试，状态变化时先查看待播列表。",
            ]),
            ("造景与照料", [
                "最多种 5 丛水草。初始有 5 种，分株会解锁更多，集齐 3 枚贝壳解锁全部 12 种。主缸无鱼或水草全部移除时，未完成的投喂或拾贝任务分别换成迎鱼或补种。",
                "在「照料」选择分区，点有藻斑的格子擦拭，也可发起全缸清洁。打开「在本页收听」可跟随鱼缸听到水声、照料声和乐曲。",
            ]),
        ]
        usage["tree"] = {LOCALE: [dict(depth=int(i > 0), text=line)
                                  for title, items in groups for i, line in enumerate([title, *items])]}
    return usage


def prepare(root, row):
    board = row["board"]
    folder = root / "boards" / board
    profile = load_base_profile(ROOT, board)
    native = read(folder / "native.json")
    meta = read(folder / "app.json")
    package = folder / (meta["id"] + ".bin")
    data = package.read_bytes()
    if (meta["supported_boards"] != [board] or meta["sha256"] != sha(data)
            or any(native[k] != v for k, v in row.items()) or row["sha256"] != sha(data)
            or meta.get("edition", "community") != row["edition"] or meta["version"] != row["version"]
            or meta["languages"] != [LOCALE] or meta["themes"] != [row["theme"]]
            or image_layout(data) != row["layout"]):
        raise ValueError(f"Package identity or layout mismatch for {board}")
    sources = native["sources"]
    if any(sha((ROOT / path).read_bytes()) != digest for path, digest in sources.items()):
        raise ValueError("Source changed after native frame verification")
    source = (ROOT / "main/boards" / board / "board.cpp").read_text()
    usage = guide(profile, row["layout"], source)
    for name in ("aquarium.ppm", "prism-front.ppm", "ecology.ppm", "care.ppm"):
        if name not in native["screens"]:
            continue
        raw = (root / "layouts" / str(row["layout"]) / name).read_bytes()
        if sha(raw) != native["screens"][name]:
            raise ValueError("Native frame changed")
        img = Image.open(io.BytesIO(raw))
        if img.size != tuple(profile["screen"]):
            raise ValueError("Incorrect native resolution")
        buf = io.BytesIO()
        img.save(buf, format="PNG", optimize=True)
        png = buf.getvalue()
        if len(png) <= 32 * 1024:
            break
    else:
        raise ValueError("No lossless native preview fits the inline budget")
    if name == "prism-front.ppm":
        usage["display"][LOCALE] += "预览为开启棱镜校准后的正面效果，首次打开为全屏。"
    source_hash = sha(json.dumps(sources, sort_keys=True).encode())
    usage["preview"] = dict(image=base64.b64encode(png).decode(), sha256=sha(png),
                            source_sha256=source_hash, width=img.width, height=img.height,
                            language=LOCALE, theme=row["theme"], simulated_state=True)
    if len(json.dumps(usage, ensure_ascii=False).encode()) > 65536:
        raise ValueError("Usage metadata exceeds its inline budget")
    meta["usage"] = usage
    out = root / "candidate" / board
    out.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(package, out / package.name)
    shutil.copyfile(folder / "partitions.csv", out / "partitions.csv")
    (out / "preview.png").write_bytes(png)
    # The launcher's local-install form accepts at most 16 KiB. Keep the inline
    # preview in the Hub metadata, out of the manifest sent to the board.
    if (folder / "app.json").stat().st_size > 16 * 1024:
        raise ValueError("Local installation manifest is too large")
    shutil.copyfile(folder / "app.json", out / "app.json")
    (out / "hub-meta.json").write_text(json.dumps(meta, ensure_ascii=False, separators=(",", ":")) + "\n")
    lines = [usage["display"][LOCALE], ""]
    lines.extend(f"{k}　{v}" for k,v in usage["controls"].items())
    lines.extend(f"\n{i}. {v}" for i,v in enumerate(usage["steps"][LOCALE], 1))
    for node in usage.get("tree", {}).get(LOCALE, []):
        lines.append(("\n" if not node["depth"] else "  · ") + node["text"])
    (out / "usage.zh-CN.txt").write_text("\n".join(lines) + "\n")
    return dict(row, frame=name, png=sha(png), source_sha256=source_hash,
                meta_sha256=sha((out / "hub-meta.json").read_bytes()),
                manifest_sha256=sha((out / "app.json").read_bytes()))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", required=True, type=Path)
    root = parser.parse_args().root.resolve()
    results = [prepare(root, row) for row in read(root / "verified-boards.json")]
    (root / "candidate-index.json").write_text(json.dumps(results, indent=2) + "\n")
    print("PASS", len(results), "installation guides and native previews")
