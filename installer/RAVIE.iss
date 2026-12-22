; Installeur Windows des plugins RAVIE (Inno Setup 6).
; Compile par la CI : iscc /DAppVersion=x.y.z /DStageDir=<dossier des .vst3> installer\RAVIE.iss
; Avec /DPrismLiveOnly : installeur de Prism Live seul (RAVIE-Prism-Live-Setup.exe, workflow prism-live-windows.yml).
; Installe les VST3 dans C:\Program Files\Common Files\VST3, le dossier qu'Ableton scanne par defaut,
; et l'appli Prism Live dans C:\Program Files\RAVIE (raccourci dans le menu Demarrer).

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef StageDir
  #define StageDir "..\dist\RAVIE-plugins"
#endif

[Setup]
AppId={{7C1E4B52-9A0D-4F3B-8E61-2D5A9000FF01}
AppName=RAVIE plugins
AppVersion={#AppVersion}
AppPublisher=RAVIE
DefaultDirName={commoncf64}\VST3
DisableDirPage=yes
DefaultGroupName=RAVIE
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
#ifdef PrismLiveOnly
OutputBaseFilename=RAVIE-Prism-Live-Setup
#else
OutputBaseFilename=RAVIE-plugins-Setup
#endif
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName=RAVIE plugins

[Languages]
Name: "french"; MessagesFile: "compiler:Languages\French.isl"

[Types]
Name: "full"; Description: "Tous les plugins"
Name: "custom"; Description: "Choisir les plugins"; Flags: iscustom

[Components]
#ifndef PrismLiveOnly
Name: "acid303"; Description: "Acid303 - synthe acid + sequenceur"; Types: full custom
Name: "acidfilter"; Description: "AcidFilter - filtre acid diode ladder"; Types: full custom
Name: "rift"; Description: "Rift - glitch / granulaire"; Types: full custom
Name: "hammer"; Description: "Hammer - kick gabber / hardcore"; Types: full custom
Name: "shred"; Description: "Shred - decoupe d'acapella"; Types: full custom
Name: "strobe"; Description: "Strobe - trance gate + pump"; Types: full custom
Name: "anthem"; Description: "Anthem - accords et arpeges eurodance"; Types: full custom
Name: "verdict"; Description: "Verdict - analyse de mastering"; Types: full custom
Name: "hoover"; Description: "Hoover - leads hardcore / gabber / tekno"; Types: full custom
Name: "euclide"; Description: "Euclide - boite a rythmes euclidienne"; Types: full custom
Name: "prism"; Description: "Prism - visuels qui reagissent au son"; Types: full custom
#endif
Name: "prismlive"; Description: "Prism Live - Prism en appli autonome (DJ sets, VJing)"; Types: full custom
#ifndef PrismLiveOnly
Name: "grind"; Description: "Grind - distorsion hardcore multibande"; Types: full custom
Name: "stab"; Description: "Stab - stabs et voix rave annees 90"; Types: full custom
Name: "orbit"; Description: "Orbit - delai et reverbe psychedeliques"; Types: full custom
Name: "surge"; Description: "Surge - riser cale sur le tempo"; Types: full custom
Name: "pump"; Description: "Pump - compresseur sidechain"; Types: full custom
Name: "surgefx"; Description: "Surge FX - montee (build-up) sur la piste"; Types: full custom
Name: "etau"; Description: "Etau - compresseur a trois bandes avec sidechain"; Types: full custom
Name: "larynx"; Description: "Larynx - chaine voix (clean, de-ess, level, dirt, air)"; Types: full custom
#endif

[Files]
#ifndef PrismLiveOnly
Source: "{#StageDir}\RAVIE Acid303.vst3\*"; DestDir: "{commoncf64}\VST3\RAVIE Acid303.vst3"; Components: acid303; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "{#StageDir}\RAVIE AcidFilter.vst3\*"; DestDir: "{commoncf64}\VST3\RAVIE AcidFilter.vst3"; Components: acidfilter; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "{#StageDir}\RAVIE Rift.vst3\*"; DestDir: "{commoncf64}\VST3\RAVIE Rift.vst3"; Components: rift; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "{#StageDir}\RAVIE Hammer.vst3\*"; DestDir: "{commoncf64}\VST3\RAVIE Hammer.vst3"; Components: hammer; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "{#StageDir}\RAVIE Shred.vst3\*"; DestDir: "{commoncf64}\VST3\RAVIE Shred.vst3"; Components: shred; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "{#StageDir}\RAVIE Strobe.vst3\*"; DestDir: "{commoncf64}\VST3\RAVIE Strobe.vst3"; Components: strobe; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "{#StageDir}\RAVIE Anthem.vst3\*"; DestDir: "{commoncf64}\VST3\RAVIE Anthem.vst3"; Components: anthem; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "{#StageDir}\RAVIE Verdict.vst3\*"; DestDir: "{commoncf64}\VST3\RAVIE Verdict.vst3"; Components: verdict; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "{#StageDir}\RAVIE Hoover.vst3\*"; DestDir: "{commoncf64}\VST3\RAVIE Hoover.vst3"; Components: hoover; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "{#StageDir}\RAVIE Euclide.vst3\*"; DestDir: "{commoncf64}\VST3\RAVIE Euclide.vst3"; Components: euclide; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "{#StageDir}\RAVIE Prism.vst3\*"; DestDir: "{commoncf64}\VST3\RAVIE Prism.vst3"; Components: prism; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "{#StageDir}\RAVIE Grind.vst3\*"; DestDir: "{commoncf64}\VST3\RAVIE Grind.vst3"; Components: grind; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "{#StageDir}\RAVIE Stab.vst3\*"; DestDir: "{commoncf64}\VST3\RAVIE Stab.vst3"; Components: stab; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "{#StageDir}\RAVIE Orbit.vst3\*"; DestDir: "{commoncf64}\VST3\RAVIE Orbit.vst3"; Components: orbit; Flags: recursesubdirs createallsubdirs ignoreversion
#endif
Source: "{#StageDir}\RAVIE Prism Live.exe"; DestDir: "{commonpf64}\RAVIE"; Components: prismlive; Flags: ignoreversion
#ifndef PrismLiveOnly
Source: "{#StageDir}\RAVIE Surge.vst3\*"; DestDir: "{commoncf64}\VST3\RAVIE Surge.vst3"; Components: surge; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "{#StageDir}\RAVIE Pump.vst3\*"; DestDir: "{commoncf64}\VST3\RAVIE Pump.vst3"; Components: pump; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "{#StageDir}\RAVIE Surge FX.vst3\*"; DestDir: "{commoncf64}\VST3\RAVIE Surge FX.vst3"; Components: surgefx; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "{#StageDir}\RAVIE Etau.vst3\*"; DestDir: "{commoncf64}\VST3\RAVIE Etau.vst3"; Components: etau; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "{#StageDir}\RAVIE Larynx.vst3\*"; DestDir: "{commoncf64}\VST3\RAVIE Larynx.vst3"; Components: larynx; Flags: recursesubdirs createallsubdirs ignoreversion
#endif

[Tasks]
Name: "desktopicon"; Description: "Raccourci de Prism Live sur le bureau"; Components: prismlive

[Icons]
Name: "{commonprograms}\RAVIE\RAVIE Prism Live"; Filename: "{commonpf64}\RAVIE\RAVIE Prism Live.exe"; Components: prismlive
Name: "{commondesktop}\RAVIE Prism Live"; Filename: "{commonpf64}\RAVIE\RAVIE Prism Live.exe"; Components: prismlive; Tasks: desktopicon

; Pare-feu : autorise Prism Live sur les reseaux prives (telecommande du telephone, Ableton Link), sans que
; Windows pose la question au premier lancement (souvent refusee par erreur, ou cachee derriere le plein ecran).
; Les reseaux publics (wifi d'un bar, d'un hotel) restent fermes. La regle est retiree a la desinstallation.
[Run]
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=""RAVIE Prism Live"""; Flags: runhidden; Components: prismlive
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall add rule name=""RAVIE Prism Live"" dir=in action=allow program=""{commonpf64}\RAVIE\RAVIE Prism Live.exe"" enable=yes profile=private,domain"; Flags: runhidden; Components: prismlive; StatusMsg: "Autorisation de Prism Live sur le reseau prive..."

[UninstallRun]
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=""RAVIE Prism Live"""; Flags: runhidden; RunOnceId: "PrismLiveFirewall"
