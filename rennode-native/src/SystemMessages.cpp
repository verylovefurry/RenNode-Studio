#include "SystemMessages.h"

namespace {

std::string PyQuote(const std::string& s) {
  std::string out = "\"";
  for (size_t i = 0; i < s.size(); ++i) {
    char c = s[i];
    if (c == '\\' && i + 1 < s.size() && s[i + 1] == 'n') {
      // Allow users to type literal `\n` in the single-line input to insert a Ren'Py line break.
      out += "\\n";
      ++i;
    } else if (c == '\\') {
      out += "\\\\";
    } else if (c == '"') {
      out += "\\\"";
    } else if (c == '\n') {
      out += "\\n";
    } else if (c == '\r') {
      continue;
    } else {
      out.push_back(c);
    }
  }
  out.push_back('"');
  return out;
}

std::string PickLang(const SystemMessageDef& d, const std::string& lang) {
  if (lang == "en") return d.defEn;
  if (lang == "ja") return d.defJa;
  if (lang == "zh-Hans") return d.defZhHans;
  if (lang == "zh-Hant") return d.defZhHant;
  return d.defKo;
}

}  // namespace

const std::vector<SystemMessageDef>& AllSystemMessageDefs() {
  static const std::vector<SystemMessageDef> defs = {
      {"yes", nullptr, "확인(예) 버튼", "Yes", "Yes",
       "예", "Yes", "はい", "是", "是"},
      {"no", nullptr, "취소(아니요) 버튼", "No", "No",
       "아니요", "No", "いいえ", "否", "否"},
      {"quit", "QUIT", "게임 종료 안내", "Are you sure you want to quit?", "Are you sure you want to quit?",
       "정말 게임을 종료하시겠습니까?",
       "Are you sure you want to quit?",
       "ゲームを終了してもよろしいですか？",
       "确定要退出游戏吗？",
       "確定要結束遊戲嗎？"},
      {"main_menu", "MAIN_MENU", "메인 메뉴 이동 안내",
       "Are you sure you want to return to the main menu?\\nThis will lose unsaved progress.",
       "Are you sure you want to return to the main menu?\nThis will lose unsaved progress.",
       "메인 메뉴로 돌아가시겠습니까?\\n저장하지 않은 진행 내용은 사라집니다.",
       "Are you sure you want to return to the main menu?\\nThis will lose unsaved progress.",
       "メインメニューに戻ってもよろしいですか？\\nセーブされていない進行状況は失われます。",
       "确定要返回主菜单吗？\\n未保存的进度将会丢失。",
       "確定要返回主選單嗎？\\n未儲存的進度將會遺失。"},
      {"overwrite_save", "OVERWRITE_SAVE", "저장 덮어쓰기 안내",
       "Are you sure you want to overwrite your save?", "Are you sure you want to overwrite your save?",
       "저장된 데이터를 덮어쓰시겠습니까?",
       "Are you sure you want to overwrite your save?",
       "このセーブデータを上書きしてもよろしいですか？",
       "确定要覆盖此存档吗？",
       "確定要覆蓋此存檔嗎？"},
      {"loading", "LOADING", "불러오기 확인 안내",
       "Loading will lose unsaved progress.\\nAre you sure you want to do this?",
       "Loading will lose unsaved progress.\nAre you sure you want to do this?",
       "불러오기를 하면 저장하지 않은 진행 내용은 사라집니다.\\n계속하시겠습니까?",
       "Loading will lose unsaved progress.\\nAre you sure you want to do this?",
       "ロードするとセーブされていない進行状況は失われます。\\nよろしいですか？",
       "读取存档会丢失未保存的进度。\\n确定要继续吗？",
       "讀取存檔會遺失未儲存的進度。\\n確定要繼續嗎？"},
      {"delete_save", "DELETE_SAVE", "저장 삭제 안내",
       "Are you sure you want to delete this save?", "Are you sure you want to delete this save?",
       "이 저장 데이터를 삭제하시겠습니까?",
       "Are you sure you want to delete this save?",
       "このセーブデータを削除してもよろしいですか？",
       "确定要删除此存档吗？",
       "確定要刪除此存檔嗎？"},
      {"are_you_sure", "ARE_YOU_SURE", "일반 확인 안내",
       "Are you sure?", "Are you sure?",
       "정말 진행하시겠습니까?",
       "Are you sure?",
       "本当によろしいですか？",
       "确定吗？",
       "確定嗎？"},
      {"continue_game", "CONTINUE", "이어하기 확인 안내",
       "Are you sure you want to continue where you left off?", "Are you sure you want to continue where you left off?",
       "마지막으로 플레이한 지점에서 이어하시겠습니까?",
       "Are you sure you want to continue where you left off?",
       "前回の続きから再開してもよろしいですか？",
       "确定要从上次离开的地方继续吗？",
       "確定要從上次離開的地方繼續嗎？"},
      {"end_replay", "END_REPLAY", "리플레이 종료 안내",
       "Are you sure you want to end the replay?", "Are you sure you want to end the replay?",
       "리플레이를 종료하시겠습니까?",
       "Are you sure you want to end the replay?",
       "リプレイを終了してもよろしいですか？",
       "确定要结束回放吗？",
       "確定要結束重播嗎？"},
      {"slow_skip", "SLOW_SKIP", "건너뛰기 시작 안내",
       "Are you sure you want to begin skipping?", "Are you sure you want to begin skipping?",
       "건너뛰기를 시작하시겠습니까?",
       "Are you sure you want to begin skipping?",
       "スキップを開始してもよろしいですか？",
       "确定要开始跳过吗？",
       "確定要開始跳過嗎？"},
      {"fast_skip_seen", "FAST_SKIP_SEEN", "다음 선택지까지 건너뛰기 안내",
       "Are you sure you want to skip to the next choice?", "Are you sure you want to skip to the next choice?",
       "다음 선택지까지 건너뛰시겠습니까?",
       "Are you sure you want to skip to the next choice?",
       "次の選択肢までスキップしてもよろしいですか？",
       "确定要跳到下一个选项吗？",
       "確定要跳到下一個選項嗎？"},
      {"fast_skip_unseen", "FAST_SKIP_UNSEEN", "미열람 대사 건너뛰기 안내",
       "Are you sure you want to skip unseen dialogue to the next choice?",
       "Are you sure you want to skip unseen dialogue to the next choice?",
       "읽지 않은 대사를 포함해 다음 선택지까지 건너뛰시겠습니까?",
       "Are you sure you want to skip unseen dialogue to the next choice?",
       "未読テキストを含めて次の選択肢までスキップしてもよろしいですか？",
       "确定要跳过未读对话直到下一个选项吗？",
       "確定要跳過未讀對話直到下一個選項嗎？"},
  };
  return defs;
}

std::string DefaultSystemMessage(const std::string& key, const std::string& lang) {
  for (const auto& d : AllSystemMessageDefs()) {
    if (key == d.key) return PickLang(d, lang);
  }
  return "";
}

std::string ResolveSystemMessage(const Json& project, const std::string& key, const std::string& lang) {
  const Json* sm = project["settings"].find("systemMessages");
  if (sm && sm->isObject()) {
    if (const Json* v = sm->find(key); v && v->isString() && !v->asString().empty()) {
      return v->asString();
    }
  }
  return DefaultSystemMessage(key, lang);
}

std::string CompileSystemMessagesRpy(const Json& project, const std::string& lang) {
  std::string out =
      "# =============================================================================\n"
      "# RenNode Studio — Ren'Py 시스템 확인 메시지 및 예/아니요 버튼 자동 현지화\n"
      "# =============================================================================\n\n"
      "init 10 python:\n";

  const auto& defs = AllSystemMessageDefs();
  for (const auto& d : defs) {
    if (!d.layoutAttr) continue;
    std::string val = ResolveSystemMessage(project, d.key, lang);
    out += "    layout." + std::string(d.layoutAttr) + " = " + PyQuote(val) + "\n";
  }

  out += "\ntranslate None strings:\n";
  for (const auto& d : defs) {
    std::string val = ResolveSystemMessage(project, d.key, lang);
    out += "    old " + PyQuote(d.rawEn) + "\n";
    out += "    new " + PyQuote(val) + "\n\n";
  }
  return out;
}
