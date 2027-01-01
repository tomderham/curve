# DAW में Curve के प्लग-इन

Curve के कई प्लग-इन Audio Units और VST3 के रूप में भी मिलते हैं, ताकि आप उन्हें Logic Pro, Ableton Live या Cubase जैसे DAW में इस्तेमाल कर सकें। ये मुफ़्त हैं, और ये वही प्लग-इन हैं: वही साउंड, वही कंट्रोल और वही प्रीसेट। Curve में ये पहले से मौजूद हैं, इसलिए वहाँ इस्तेमाल करने के लिए आपको इन वर्शन की ज़रूरत नहीं है, और Curve इन्हें अपने मेनू में नहीं दिखाता।

## इन्हें इंस्टॉल करें

इनके लिए Apple सिलिकॉन या Intel प्रोसेसर वाले Mac पर macOS 14.2 या बाद का वर्शन चाहिए।

1. [Curve_FX_Installer.pkg](https://github.com/tomderham/curve/releases/latest/download/Curve_FX_Installer.pkg) डाउनलोड करें और उसे खोलें। यह सभी प्लग-इन दोनों फ़ॉर्मैट में इंस्टॉल करता है। कुछ को छोड़ने के लिए, इंस्टॉलेशन के प्रकार वाले पेज पर कस्टमाइज़ करने के बटन पर क्लिक करें।
2. अपना DAW खोलें, या उसे बंद करके फिर से खोलें। सभी प्लग-इन के नाम Curve से शुरू होते हैं, और उनका निर्माता Curve FX है।

Curve के हर रिलीज़ के साथ उसी वर्शन नंबर का एक इंस्टॉलर आता है। अपडेट करने के लिए नया इंस्टॉलर चलाएँ।

इन्हें हटाने के लिए, अपना DAW बंद करें, फिर `/Library/Audio/Plug-Ins/Components` और `/Library/Audio/Plug-Ins/VST3` से वे प्लग-इन डिलीट करें जिनके नाम Curve से शुरू होते हैं।

## कौन-कौन से हैं

- [एम्प और कैबिनेट](amps-and-cabinets.md): Guitar Amp, Bass Amp, IR Loader
- [Drive और Saturation](drive-and-saturation.md): Drive, Saturation
- [EQ और डायनामिक्स](eq-and-dynamics.md): Graphic EQ, Exciter, Noise Gate, Compressor, De-Esser
- [Modulation और फ़िल्टर](modulation-and-filters.md): BBD Modulation, Phaser, Tremolo, Rotary, Envelope Filter
- [Delay और Reverb](delay-and-reverb.md): Digital Delay, Tape Echo, Granular, Reverb
- [ट्यूनिंग और Pitch](tuning-and-pitch.md): Chords, Harmony Ideas, Pitch, Resonator
- [स्टीरियो (Stereo)](stereo.md): Widener
- [हेडफ़ोन EQ और करेक्शन](eq-and-autoeq.md): Headphone Speaker Emulation
- [लूप](loops.md): Looper

## DAW में क्या अलग है

- **विंडो** हमेशा सारे कंट्रोल दिखाती है। इसे बड़ा या छोटा करने के लिए इसका निचला दायाँ कोना ड्रैग करें। इसका साइज़ आपके प्रोजेक्ट के साथ सेव होता है।
- **ऑटोमेशन** नॉब और स्विच के लिए काम करता है, लेकिन मॉडल, सर्किट, मोड या शैली के चुनाव के लिए नहीं, और Reverb के कैरेक्टर के लिए भी नहीं। आपका प्रोजेक्ट इन्हें फिर भी सेव करता है।
- **MIDI Learn**, सीन और फ़ुटस्विच Curve के अपने हैं। DAW में इनकी जगह उसके ऑटोमेशन और कंट्रोलर असाइनमेंट का इस्तेमाल करें। Looper के बटन ऑटोमेट किए जा सकते हैं, इसलिए आप उन्हें किसी फ़ुट कंट्रोलर पर असाइन कर सकते हैं।
- **प्रीसेट**, जो आप किसी प्लग-इन के लिए सेव करते हैं, Curve और आपके DAW दोनों में उपलब्ध रहते हैं।
- **Chords** साउंड को कुछ सेकंड रोककर रखता है, जैसा वह Curve में करता है, और आपका DAW दूसरे ट्रैक को उसी हिसाब से देर से बजाता है। रिकॉर्ड करते समय या लाइव बजाते समय इसे बंद कर दें।
- **Harmony Ideas** उस ट्रैक पर लगता है जो लूप बजाता है। इसे MIDI कीबोर्ड से कॉर्ड देने के लिए, आपके DAW में किसी ऑडियो इफ़ेक्ट को MIDI भेजने की सुविधा होनी चाहिए।
- **Looper** अपना लूप आपके प्रोजेक्ट के साथ सेव नहीं करता। किसी लूप को रखने के लिए **Save as File...** पर क्लिक करें।
