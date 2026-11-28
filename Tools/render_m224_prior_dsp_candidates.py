"""Render M224 slow voice samples with the selected prior radio chain and Generation Kill source texture."""
from __future__ import annotations
import json
from pathlib import Path
import subprocess
import sys
import numpy as np
import soundfile as sf
from scipy import signal
from scipy.signal import resample_poly
ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/"ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/voice-approach-audition-04-slower-beeps"
SOURCE=ROOT/"ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/radio-reference-excerpts/generation-kill-chatter-30m00s.wav"
VOICE=OUT/"clipped_urgent_slow80_dry.wav"
BED=OUT/"generation-kill-between-transmissions-bed-source.wav"
PROFILE=ROOT/"ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/voice-approach-audition-03-dry-voice/radio_profile.json"
TONE_TARGETS_DBFS=(-44.0,-40.0,-36.0)
DSP={"low_cut_hz":332,"high_cut_hz":2600,"threshold_dbfs":-25,"ratio":6.0,"makeup_db":6,"overdrive":1.4,"static_dbfs":-45,"speech_rate":1.0,"crunch_rate":8000,"bit_depth":8,"output_rate":24000,"seed":8110}
def render(dry:Path, output:Path):
 args=[sys.executable,str(ROOT/"radio_fx.py"),"process","--input",str(dry),"--profile",str(PROFILE),"--noise",str(BED),"--output",str(output),"--low-cut",str(DSP["low_cut_hz"]),"--high-cut",str(DSP["high_cut_hz"]),"--threshold",str(DSP["threshold_dbfs"]),"--ratio",str(DSP["ratio"]),"--makeup",str(DSP["makeup_db"]),"--overdrive",str(DSP["overdrive"]),"--static-dbfs",str(DSP["static_dbfs"]),"--speech-rate",str(DSP["speech_rate"]),"--crunch-rate",str(DSP["crunch_rate"]),"--bit-depth",str(DSP["bit_depth"]),"--output-rate",str(DSP["output_rate"]),"--seed",str(DSP["seed"])]
 subprocess.run(args,cwd=ROOT,check=True)
def band_rms_db(audio, rate, low, high):
 sos=signal.butter(4,[low,high],btype="bandpass",fs=rate,output="sos")
 x=signal.sosfiltfilt(sos,audio).astype(np.float32)
 return float(20*np.log10(np.sqrt(np.mean(x*x)+1e-15)))
def main():
 OUT.mkdir(parents=True,exist_ok=True)
 # Restore the exact prior radio processing with the Generation Kill bed, no extra opening tone.
 base_path=OUT/"clipped_urgent_slow80_gk_static_target03.wav"
 render(VOICE,base_path)
 renders=[base_path]
 x,sr=sf.read(SOURCE,dtype="float32",always_2d=True)
 tone=x[int(6.38*sr):int(6.57*sr)].mean(axis=1)
 tone=signal.sosfiltfilt(signal.butter(4,[900,1100],btype="bandpass",fs=sr,output="sos"),tone).astype(np.float32)
 fade=max(1,int(.008*sr)); env=np.ones(len(tone),np.float32);env[:fade]=np.linspace(0,1,fade);env[-fade:]=np.linspace(1,0,fade);tone*=env
 tone24=resample_poly(tone,24000,sr).astype(np.float32)
 voice,vr=sf.read(VOICE,dtype="float32"); voice24=resample_poly(voice,24000,vr).astype(np.float32)
 gap=np.zeros(round(.12*24000),np.float32)
 for target in TONE_TARGETS_DBFS:
  rms=float(np.sqrt(np.mean(tone24*tone24)+1e-15)); layer=tone24*(10**(target/20))/max(rms,1e-12)
  dry=np.concatenate([layer,gap,voice24])
  stem=f"clipped_urgent_slow80_gk_beep_{int(abs(target)):02d}dbfs"
  dry_path=OUT/(stem+"_dry.wav"); out=OUT/(stem+"_target03.wav")
  sf.write(dry_path,dry,24000,subtype="PCM_16");render(dry_path,out);renders.append(out)
  print(out.name,flush=True)
 measurements={}
 for p in renders:
  audio,rate=sf.read(p,dtype="float32"); probe=audio[:int(.19*rate)]
  measurements[p.name]={"opening_900_1100_hz_rms_dbfs":round(band_rms_db(probe,rate,900,1100),2),"opening_broadband_rms_dbfs":round(float(20*np.log10(np.sqrt(np.mean(probe*probe)+1e-15))),2)}
 meta={"signal_level_measurements_not_perceptual_judgments":measurements,"source_excerpt":"generation-kill-chatter-30m00s.wav","tone_crop_seconds":[6.38,6.57],"tone_bandpass_hz":[900,1100],"measured_source_tone_center_hz":1001.3,"measured_raw_tone_rms_dbfs":-43.37,"target_tone_input_rms_dbfs":list(TONE_TARGETS_DBFS),"bed_source":"generation-kill-between-transmissions-bed-source.wav","target_chain":"voice-approach-audition-03-dry-voice","radio_settings":DSP,"approved_bed_level_dbfs":-45,"voice_source":VOICE.name,"note":"Exploratory source-derived tone gain comparisons. The exact audition 03 radio settings, bed, script, and tone timing are held constant; in-band measurements are signal checks, not perceptual scores."}
 (OUT/"beep-gain-comparison.json").write_text(json.dumps(meta,indent=2),encoding="utf-8")
if __name__=="__main__":main()
