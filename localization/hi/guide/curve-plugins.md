# Curve Plug-ins

Curve अपने खुद के प्लग-इन के साथ आता है। किसी प्रीसेट में एक जोड़ने के लिए, एडिटर के बैकग्राउंड पर राइट-क्लिक करें और Curve Plug-ins चुनें।

कोई कंट्रोल क्या करता है यह देखने के लिए उस पर पॉइंटर ले जाएँ, और ज़्यादातर विंडो में इस गाइड का उस प्लग-इन वाला हिस्सा खोलने के लिए ऊपर ? पर क्लिक करें।

## प्लग-इन खोजें

- [EQ और डायनामिक्स](eq-and-dynamics.md): Parametric EQ, Graphic EQ, Exciter, Noise Gate, Compressor, De-Esser, Clipper, Volume
- [हेडफ़ोन EQ और करेक्शन](eq-and-autoeq.md): AutoEQ के हेडफ़ोन प्रोफ़ाइल, EQ फ़ाइलें, Headphone Crossfeed, Headphone Speaker Emulation
- [एम्प और कैबिनेट](amps-and-cabinets.md): Guitar Amp, Bass Amp, NAM Loader, IR Loader
- [Drive और Saturation](drive-and-saturation.md): Drive, Saturation
- [Modulation और फ़िल्टर](modulation-and-filters.md): BBD Modulation, Phaser, Tremolo, Rotary, Envelope Filter
- [Delay और Reverb](delay-and-reverb.md): Digital Delay, Tape Echo, Reverb
- [ट्यूनिंग और Pitch](tuning-and-pitch.md): Tuner, Chords, Harmony Ideas, Pitch, Resonator
- [स्टीरियो](stereo.md): Widener, Stereo Utility, Pan
- [लूप](loops.md): Looper, Loop Player
- [टूल और प्लेबैक](tools-and-playback.md): Transport, Score Viewer, Music Remote, Audio Recorder, Player, Metronome
- [यूटिलिटी](utilities.md): Gain, Meter, A/B Switch, Matrix Convolver, IR Capture, NAM Capture, Sample Delay, Invert Phase, Mid/Side Encoder, Mid/Side Decoder

## विंडो

ज़्यादातर प्लग-इन विंडो का साइज़ बदला जा सकता है, और छोटी होने पर वे कम चीज़ें दिखाती हैं, जैसे किसी स्टेज लेआउट में फ़िट होने के लिए। कई विंडो सारे कंट्रोल से, सिर्फ़ बजाते समय काम आने वाले कंट्रोल तक, और फिर इफ़ेक्ट को चालू और बंद करने वाले सिर्फ़ एक फ़ुटस्विच तक जाती हैं। सब कुछ दिखाने वाले साइज़ के लिए टाइटल बार के हरे बटन पर क्लिक करें, और वापस जाने के लिए उस पर फिर क्लिक करें।

![Drive की विंडो, सारे कंट्रोल के साथ, सिर्फ़ बजाते समय काम आने वाले कंट्रोल के साथ, और सिर्फ़ उसके फ़ुटस्विच के साथ](images/window-sizes@2x.png)

फ़ुटस्विच, या कुछ प्लग-इन पर पावर बटन, वही करता है जो प्लग-इन के नोड का बायपास बटन। इफ़ेक्ट चालू होने पर इसकी लाइट जली रहती है।

किसी विंडो में हर साइज़ पर एक ही चीज़ दिखाने के लिए, उसके बैकग्राउंड पर राइट-क्लिक करें और इनमें से एक चुनें। कुछ प्लग-इन में ये सभी नहीं होते।

- **Live Controls:** बजाते समय काम आने वाले कंट्रोल, और फ़ुटस्विच।
- **Custom Controls:** आपके चुने हुए ज़्यादा से ज़्यादा आठ कंट्रोल, फ़ुटस्विच के बगल में। दूसरे चुनने के लिए उनके बाद के + पर क्लिक करें, या किसी को खिसकाने या हटाने के लिए उस पर राइट-क्लिक करें।
- **Footswitch Only:** सिर्फ़ फ़ुटस्विच।
- **Native UI:** फिर से विंडो के साइज़ के साथ बदलने लगती है।

यह चुनाव प्रीसेट के [विंडो लेआउट](editor.md#व-ड-ल-आउट) के हिस्से के रूप में सेव होता है।

## एक प्लग-इन के प्रीसेट

कई इफ़ेक्ट के अपने प्रीसेट होते हैं, जो Curve के प्रीसेट से अलग हैं। विंडो के ऊपर की पट्टी मौजूदा प्रीसेट दिखाती है, और अगर आपने उसके बाद कोई सेटिंग बदली हो तो उसके नाम के बाद * होता है।

- Factory Presets या अपने User Presets में से एक चुनने के लिए नाम पर क्लिक करें, या एक-एक करके बदलने के लिए ‹ या › पर क्लिक करें।
- उसी मेनू में, Save As... मौजूदा सेटिंग्स को आपके अपने प्रीसेट के रूप में सेव करता है। Save, Rename... और Delete लोड किए हुए प्रीसेट को बदलते हैं।
- Show User Presets in Finder वह फ़ोल्डर खोलता है जिसमें वे रखे हैं।

इन्हें लोड करने से इफ़ेक्ट चालू या बंद नहीं होता। Curve के अपने प्रीसेट हर प्लग-इन की सेटिंग्स सेव करते हैं, इसलिए उन्हें बनाए रखने के लिए इफ़ेक्ट का प्रीसेट सेव करने की ज़रूरत नहीं है।

## MIDI से सीखे जा सकने वाले कंट्रोल

हर प्लग-इन क्या उपलब्ध कराता है, इसके लिए [MIDI कंट्रोल](midi-control.md) देखें।
