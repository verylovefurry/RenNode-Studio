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

define narrator = Character(None, callback=rn_make_typing_callback("assets/audio/pong_beep.opus", 0.35))
define rn_nvl_narrator = Character(None, kind=nvl, callback=rn_make_typing_callback("assets/audio/pong_beep.opus", 0.35))

define ch_eileen = Character("에일린", who_color="#86efac", callback=rn_make_typing_callback("assets/audio/pong_beep.opus", 0.35))
define ch_eileen_nvl = Character("에일린", kind=nvl, who_color="#86efac", callback=rn_make_typing_callback("assets/audio/pong_beep.opus", 0.35))
define ch_lucy = Character("루시", who_color="#fda4af", callback=rn_make_typing_callback("assets/audio/pong_beep.opus", 0.35))
define ch_lucy_nvl = Character("루시", kind=nvl, who_color="#fda4af", callback=rn_make_typing_callback("assets/audio/pong_beep.opus", 0.35))

# 캐릭터 스탠딩 에셋
image ch_eileen sp_mkckvm = "assets/characters/eileen_happy.png" # 에일린 (기본복/기본/미소)
image ch_eileen sp_o7nqoc = "assets/characters/eileen_vhappy.png" # 에일린 (기본복/기본/활짝 웃음)
image ch_eileen sp_1ee9gf = "assets/characters/eileen_concerned.png" # 에일린 (기본복/기본/걱정)
image ch_lucy sp_mkckvm = "assets/characters/lucy_happy.png" # 루시 (기본복/기본/미소)
image ch_lucy sp_yz3nai = "assets/characters/lucy_mad.png" # 루시 (기본복/기본/화남)

# 배경 에셋
image bg_1sqr5y = Transform("assets/bg/bg_washington.jpg", fit="cover") # 워싱턴 광장
image bg_75tx8p = Transform("assets/bg/bg_whitehouse.jpg", fit="cover") # 화이트하우스
image bg_r5macm = Transform("assets/bg/bg_cave.jpg", fit="cover") # 비밀 동굴