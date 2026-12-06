# =============================================================================
# RenNode Studio — 캐릭터, NVL 화자, 배경, 타이핑 효과음 콜백 정의
# =============================================================================

init python:
    renpy.music.register_channel("typing", mixer="sfx", loop=False, stop_on_mute=True, tight=False)
    def rn_make_typing_callback(sound_path, vol=0.5):
        def _cb(event, interact=True, **kwargs):
            if not interact or not sound_path:
                return
            if event == "show":
                renpy.sound.play(sound_path, channel="typing", loop=True, relative_volume=vol)
            elif event in ("slow_done", "end"):
                renpy.sound.stop(channel="typing")
        return _cb

define rn_nvl_narrator = Character(None, kind=nvl)


# 움직이는 이미지 (GIF/WebP에서 추출한 프레임)
image rn_anim_102e35m:
    "assets/anim/102e35m/f000.png"
    pause 0.100
    "assets/anim/102e35m/f001.png"
    pause 0.100
    "assets/anim/102e35m/f002.png"
    pause 0.100
    "assets/anim/102e35m/f003.png"
    pause 0.100
    "assets/anim/102e35m/f004.png"
    pause 0.100
    "assets/anim/102e35m/f005.png"
    pause 0.100
    "assets/anim/102e35m/f006.png"
    pause 0.100
    "assets/anim/102e35m/f007.png"
    pause 0.100
    "assets/anim/102e35m/f008.png"
    pause 0.100
    "assets/anim/102e35m/f009.png"
    pause 0.100
    "assets/anim/102e35m/f010.png"
    pause 0.100
    "assets/anim/102e35m/f011.png"
    pause 0.100
    "assets/anim/102e35m/f012.png"
    pause 0.100
    "assets/anim/102e35m/f013.png"
    pause 0.100
    "assets/anim/102e35m/f014.png"
    pause 0.100
    "assets/anim/102e35m/f015.png"
    pause 0.100
    repeat

# 캐릭터 스탠딩 에셋

# 배경 에셋

# 기타 이미지
image cat_cat_dance = "rn_anim_102e35m" # cat-cat-dance