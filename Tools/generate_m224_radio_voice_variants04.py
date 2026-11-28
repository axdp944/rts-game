"""Generate slow-paced Qwen VoiceDesign radio audition variants for M224."""
from __future__ import annotations
import json
from pathlib import Path
import numpy as np
import soundfile as sf
import torch
from qwen_tts import Qwen3TTSModel
ROOT=Path(__file__).resolve().parents[1]
OUTPUT=ROOT/"ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/voice-approach-audition-04-slower-beeps"
MODEL="Qwen/Qwen3-TTS-12Hz-1.7B-VoiceDesign"
SCRIPT="Steel Rain, Viper One. Adjust fire, grid. Grid four eight two, nine one five. Enemy squad in the open. Over."
VARIANTS={
 "baseline_slow":("American male infantry squad leader, low-mid pitch, slightly rough and breathy, focused field-radio delivery; use the same natural restrained urgency as a soldier giving a concise report. Speak distinctly slower than a typical fast radio read, with relaxed conversational pacing, small irregular pauses between clauses, clear but not exaggerated number groups, and a natural falling cadence on the final word Over. Close dry speech only: no room reflections, reverb, echo, filtering, static, or sound effects. Do not sound like a narrator.",8114),
 "close_dry_slow":("American male infantry forward observer speaking close to a handheld field radio. Low-mid pitch, lightly rough, controlled and direct. Keep the natural close dry voice from the previous close-dry direction, but slow the tempo noticeably: unhurried conversational phrasing, brief varied pauses, clear grid digits, natural breath, and an unforced falling Over. No room reflections, reverb, echo, filtering, static, or sound effects; not an announcer.",8115),
 "clipped_urgent_slow":("American male infantry squad leader with a low-mid, slightly gritty natural voice giving a field-radio report. Preserve clipped connected phrasing and restrained urgency, but speak more slowly and less mechanically than a rapid radio read; use uneven natural timing, brief pauses after callsign and grid, clear consonants, and a firm falling Over. Close dry speech only, no reverb, echo, radio filtering, static, or sound effects. Do not shout or narrate.",8116),
}
def main():
 OUTPUT.mkdir(parents=True,exist_ok=True)
 model=Qwen3TTSModel.from_pretrained(MODEL,device_map="cuda:0",dtype=torch.float16,attn_implementation="sdpa")
 meta={"model":MODEL,"script":SCRIPT,"variants":{}}
 for name,(instruction,seed) in VARIANTS.items():
  torch.manual_seed(seed)
  waves,rate=model.generate_voice_design(text=SCRIPT,language="English",instruct=instruction,max_new_tokens=220)
  audio=np.asarray(waves[0],dtype=np.float32)
  peak=float(np.max(np.abs(audio))) if len(audio) else 0
  if peak>0: audio*=min(.92/peak,1.0)
  path=OUTPUT/f"{name}_dry.wav"; sf.write(path,audio,rate,subtype="PCM_16")
  meta["variants"][name]={"instruction":instruction,"seed":seed,"audio_file":path.name,"duration_seconds":round(len(audio)/rate,3),"sample_rate_hz":rate}
  print(path.name,round(len(audio)/rate,2),flush=True)
 (OUTPUT/"generation.json").write_text(json.dumps(meta,indent=2),encoding="utf-8")
if __name__=="__main__": main()
