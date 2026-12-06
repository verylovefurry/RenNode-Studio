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

define ch_e = Character("에일린", who_color="#c8ffc8", what_font="assets/fonts/b.otf")
define ch_e_nvl = Character("에일린", kind=nvl, who_color="#c8ffc8", what_font="assets/fonts/b.otf")
define ch_l = Character("루시", who_color="#ffc8c8")
define ch_l_nvl = Character("루시", kind=nvl, who_color="#ffc8c8")

# 움직이는 이미지 (GIF/WebP에서 추출한 프레임)
image rn_anim_cov:
    "assets/anim/cov/f0.png"
    pause 0.050
    "assets/anim/cov/f1.png"
    pause 0.100
    repeat

# 캐릭터 스탠딩 에셋
image ch_e sp_happy = "assets/characters/eileen_happy.png" # 에일린 (기본복/기본/happy)
image ch_e sp_vhappy = "assets/characters/eileen_vhappy.png" # 에일린 (기본복/기본/vhappy)
image ch_e sp_concerned = "assets/characters/eileen_concerned.png" # 에일린 (기본복/기본/concerned)
image ch_l sp_happy = "assets/characters/lucy_happy.png" # 루시 (기본복/기본/happy)
image ch_l sp_mad = "assets/characters/lucy_mad.png" # 루시 (기본복/기본/mad)

# 배경 에셋
image bg_washington = Transform("assets/bg/washington.jpg", fit="cover") # washington
image bg_whitehouse = Transform("assets/bg/whitehouse.jpg", fit="cover") # whitehouse
image bg_cave = Transform("assets/bg/cave.jpg", fit="cover") # cave
image bg_60rq36 = Transform("assets/bg/asset_u1grn7se.jpg", fit="cover") # 교실 (밤)

# 기타 이미지
image img_3 stars = "assets/images/asset_uz2y4ml.png" # 3 Stars!
image img_3 stars_2 = "rn_anim_cov" # 3 stars
image image = "assets/images/x.png" # 