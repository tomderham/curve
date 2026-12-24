# Curve Plug-ins

Curve में ये प्लग-इन शामिल हैं। किसी प्रीसेट में प्लग-इन जोड़ने के लिए, एडिटर के बैकग्राउंड पर राइट-क्लिक करें और Curve Plug-ins चुनें। वहाँ ये हेडिंग के अनुसार समूहित हैं, और टूल सबसे पहले हैं।

कोई कंट्रोल क्या करता है, यह देखने के लिए उनकी किसी विंडो में उस पर पॉइंटर ले जाएँ, चाहे एडिटर खुला हो या नहीं।

Meter, Tuner, Audio Recorder, Looper, Player, Metronome या Music Remote की विंडो छोटी करें, उदाहरण के लिए किसी स्टेज लेआउट में फ़िट करने के लिए, तो वह बजाने वाले कंट्रोल रखती है, और छोटी होने के साथ विकल्प हटाती जाती है। उन्हें वापस पाने के लिए उसे बड़ा करें।


Graphic EQ, Exciter, Gain, Volume, Compressor, Clipper, Pan, Stereo Utility, Widener, Sample Delay, Headphone Crossfeed, Headphone Speaker Emulation, IR Loader, NAM Loader, Noise Gate, A/B Switch और इफ़ेक्ट्स (BBD Modulation, Digital Delay, Drive, Envelope Filter, Phaser, Pitch, Reverb, Resonator, Saturation, Tape Echo और Tremolo) की विंडो का आकार बदला जा सकता है, और उनके कंट्रोल उसी के हिसाब से बड़े या छोटे हो जाते हैं। जिनमें फ़ुटस्विच है, वे काफ़ी छोटी करने पर सिर्फ़ फ़ुटस्विच दिखाती हैं, उदाहरण के लिए किसी स्टेज लेआउट से उसे चालू-बंद करने के लिए। विंडो का टाइटल बार बताता है कि कौन-सा मॉडल है, जैसे Rodent; अगर लॉक की गई विंडो के टाइटल बार कुछ नहीं दिखाते (Nothing), तो नाम फ़ुटस्विच के ऊपर, या Live Controls या Custom Controls के ऊपर दिखता है। Compressor, Graphic EQ, NAM Loader, Noise Gate, Volume और इफ़ेक्ट्स पहले सिर्फ़ वे कंट्रोल दिखाते हैं जो बजाते समय काम आते हैं, जैसे किसी पेडल के अपने नॉब। A/B Switch, Sample Delay, Gain, Pan और Stereo Utility में फ़ुटस्विच नहीं है, और वे उतनी ही छोटी होती हैं जितने में उनके कंट्रोल पढ़े जा सकें।

टाइटल बार का हरा बटन इनमें से किसी भी विंडो को ऐसे आकार में ले जाता है जिसमें उसके सभी कंट्रोल दिखते हैं, और फिर वापस पहले के आकार में।

किसी विंडो में हर आकार पर एक ही चीज़ दिखाने के लिए, उसके बैकग्राउंड या फ़ुटस्विच पर राइट-क्लिक करें, या उसके नोड के मेनू में Plug-in Window Shows इस्तेमाल करें, और Live Controls (बजाते समय काम आने वाले कंट्रोल और फ़ुटस्विच), Custom Controls (आपके चुने कंट्रोल) या Footswitch Only चुनें। Native UI चुनने पर विंडो फिर से अपने आकार के हिसाब से बदलती है। Clipper, Exciter, Headphone Crossfeed, Headphone Speaker Emulation, IR Loader और Widener में Live Controls नहीं है। Clipper, Headphone Crossfeed और Headphone Speaker Emulation में फ़ुटस्विच की जगह पावर बटन है, इसलिए उनके मेनू में Power Button Only है। Gain, Pan, Stereo Utility, Sample Delay और A/B Switch में भी पावर बटन है, और वे हर आकार पर सभी कंट्रोल दिखाते हैं। छोटा करने पर A/B Switch सिर्फ़ एक बटन दिखाता है, जो उसके विकल्पों में बारी-बारी से जाता है। हरा बटन अब भी सभी कंट्रोल दिखाता है, और फिर विंडो को पहले जैसा कर देता है। यह चुनाव विंडो लेआउट के हिस्से के तौर पर सेव होता है। किसी दूसरे ऐप में, जहाँ Curve के इफ़ेक्ट प्लग-इन के तौर पर चलते हैं, यह विंडो बंद होने तक रहता है, और Custom Controls नहीं होता।

Custom Controls फ़ुटस्विच के साथ आपके चुने हुए ज़्यादा से ज़्यादा आठ कंट्रोल दिखाता है। शुरुआत में इसमें बजाते समय काम आने वाले कंट्रोल होते हैं। दूसरे चुनने के लिए उनके बाद वाले + पर क्लिक करें, या किसी एक को खिसकाने या हटाने के लिए उस पर राइट-क्लिक करें, जैसे [दूसरे प्लग-इन](editor.md) में। जो कंट्रोल मौजूदा मॉडल इस्तेमाल नहीं करता, वह धुंधला दिखता है और अपनी जगह पर रहता है। IR Loader में Next IR और Previous IR, और NAM Loader में Next Model और Previous Model भी शामिल किए जा सकते हैं।

ज़्यादातर इफ़ेक्ट विंडो किसी यूनिट के सामने वाले हिस्से की तरह बनी हैं: मुख्य कंट्रोल एक पैनल पर हैं, और बारीक कंट्रोल व Curve के अपने कंट्रोल उसके नीचे। पैनल में एक खिड़की दिखाती है कि मौजूदा सेटिंग पर इफ़ेक्ट क्या करता है, जिसे इफ़ेक्ट ख़ुद निकालता है, और सेटिंग बदलने पर यह फिर से बनती है; आप जो बजाते हैं उसके साथ यह हिलती नहीं। BBD Modulation और Phaser अपनी स्वीप दिखाते हैं, और Analog Delay अपने रिपीट; Envelope Filter, कि उसका फ़िल्टर दो बजाए गए नोटों के पीछे कैसे चलता है; Compressor, वे दो नोट अंदर और बाहर; Tremolo, समय के साथ उसका लेवल; Saturation और Drive, एक साइन अंदर और बाहर; Tape Echo, उसका टेप और वे हेड जिन्हें Mode चुनता है; Reverb और Digital Delay, शोर के एक छोटे झोंके के बाद क्या आता है; Exciter, Tune पर एक टोन और उसमें जोड़े गए हार्मोनिक्स; Resonator, वह कॉर्ड जो वह पिंक नॉइज़ में बजाता है; Graphic EQ, उसका रिस्पॉन्स; Headphone Crossfeed, कि एक तरफ़ की आवाज़ हर कान तक कितनी पहुँचती है; Headphone Speaker Emulation, स्पीकरों के बाद कमरे की आवाज़; Widener, कि Double के नोट या Micro-Pitch की कॉपियाँ मूल आवाज़ के मुकाबले कहाँ पड़ती हैं (पहले या बाद में, ऊँची या नीची, और जितनी तेज़ उतनी बड़ी), और Spread और Width में बीच और किनारों के लेवल; IR Loader, समय के साथ IR का लेवल, या किसी कैबिनेट का फ़्रीक्वेंसी रिस्पॉन्स; और Pitch, आपके नोट के साथ हर आवाज़ की पिच और लेवल (Bend में समय के साथ पिच, जब पेडल हील से टो तक जाकर लौटता है, या Hold दबाकर छोड़ा जाता है)। Noise Gate की खिड़की उसका लाइव मीटर है, और लाइव रीडआउट, जैसे Tremolo की अभी की रेट, भी उसी खिड़की में दिखते हैं।

इनमें से ज़्यादातर विंडो में सबसे ऊपर एक बार होता है। उस प्लग-इन के बारे में इस गाइड का हिस्सा खोलने के लिए बार के दाएँ सिरे पर ? पर क्लिक करें। जिन इफ़ेक्ट्स में प्रीसेट हैं (BBD Modulation, Compressor, Digital Delay, Drive, Envelope Filter, Exciter, Graphic EQ, Noise Gate, Phaser, Pitch, Resonator, Reverb, Saturation, Tape Echo, Tremolo, Volume और Widener), वे वहाँ मौजूदा प्रीसेट का नाम भी दिखाते हैं। Factory Presets में से कोई या अपने User Presets में से कोई लोड करने के लिए नाम पर क्लिक करें, या उनमें एक-एक करके आगे-पीछे जाने के लिए ‹ या › पर क्लिक करें। नाम के बाद * का मतलब है कि प्रीसेट लोड होने के बाद कोई सेटिंग बदली है।

उसी मेनू में Save As... मौजूदा सेटिंग्स को आपके अपने प्रीसेट के रूप में सेव करता है, और Save, Rename... और Delete लोड किए गए प्रीसेट को बदलते हैं। आपके प्रीसेट ~/Library/Audio/Presets/Curve में, हर इफ़ेक्ट के लिए एक फ़ोल्डर में रखे जाते हैं; Show User Presets in Finder उसे खोलता है। प्रीसेट लोड करने पर Bypass जैसा है वैसा ही रहता है, और वे कंट्रोल भी जिन्हें आप सेट करने के बजाय बजाते हैं, जैसे Reverb में Freeze। Curve प्रीसेट हर प्लग-इन की सेटिंग्स को उस प्रीसेट के नाम के साथ रखता है जिससे वे आई थीं। विंडो को काफ़ी छोटा करें तो बार गायब हो जाता है।

## प्लग-इन खोजें

- [टूल और प्लेबैक](tools-and-playback.md): Transport, Score Viewer, Music Remote, Audio Recorder, Looper, Player, Loop Player, Metronome
- [EQ और डायनामिक्स](eq-and-dynamics.md): Parametric EQ, Graphic EQ, Exciter, Gain, Volume, Noise Gate, Compressor, Clipper, Meter
- [एम्प, हेडफ़ोन और स्टीरियो](amps-headphones-stereo.md): IR Loader, NAM Loader, Headphone Crossfeed, Headphone Speaker Emulation, Pan, Stereo Utility, Widener, Mid/Side Encoder, Mid/Side Decoder, Sample Delay, Invert Phase, A/B Switch
- [ट्यूनिंग और Pitch](tuning-and-pitch.md): Tuner, Chords, Pitch, Resonator
- [Drive और Saturation](drive-and-saturation.md): Drive, Saturation
- [Modulation और फ़िल्टर](modulation-and-filters.md): BBD Modulation, Phaser, Tremolo, Envelope Filter
- [Delay और Reverb](delay-and-reverb.md): Digital Delay, Tape Echo, Reverb

## MIDI से सीखे जा सकने वाले कंट्रोल

हर प्लग-इन क्या उपलब्ध कराता है, इसके लिए [MIDI कंट्रोल](midi-control.md) देखें।
