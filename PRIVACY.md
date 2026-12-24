# Yellow Belly plugins: privacy policy

Last changed: 24 December 2026

This policy covers every Yellow Belly plugin: Clean Downsampler, RoboPitch, MathParameter, Parameter, LyricScribe,
Frequency Maximizer and Fizzy.

## The short version

The plugins collect nothing. There are no accounts, no ads, no analytics, no crash reports and no tracking. Your audio,
lyrics and projects stay on your computer. The author never receives them.

## When a plugin uses the internet

Never on its own. Only these buttons do, and only when you press them:

- **UPDATE** asks GitHub for the newest version and downloads it if yours is older. If the plugin can't replace itself, it
  opens the download page in your browser instead. As with any website, GitHub sees your IP address, the time and the name
  of the plugin. It doesn't get your audio, your projects or your name from the plugin.
- **Terms, Privacy and the other links** open a page on GitHub in your browser.
- **Get models** in LyricScribe opens a Hugging Face page in your browser, where you can download a speech model.
  LyricScribe then does all its listening on your own computer.

Those companies handle what they receive under their own policies:

- GitHub: https://docs.github.com/site-policy/privacy-policies/github-general-privacy-statement
- Hugging Face: https://huggingface.co/privacy

## What the author can see

GitHub shows how many times each file was downloaded and general visitor numbers for the page. They don't say who anyone is.
If you open an issue on GitHub, it is public, along with your GitHub name.

The author doesn't sell or share personal data, and has none to sell.

## What is saved on your computer

- **Your DAW's project files** hold each plugin's settings. Fizzy also saves copies of the samples you load and the folder
  they came from. LyricScribe also saves the transcript, your hint words and the location of the speech model. A folder path
  can contain your computer user name. Whoever you give a project file to gets all of this too.
- **RoboPitch** saves its colour theme, and any presets you make in Documents/RoboPitch.
- **Fizzy** puts sounds you export or drag out in Documents/Yellow Belly/Fizzy.
- **LyricScribe** reads speech models from its LyricScribe/models folder, and saves transcripts where you tell it to.
- **A small file** in a "Yellow Belly" settings folder remembers that you have seen the notice a plugin shows the first
  time. It holds nothing about you.
- **Updates** are downloaded to a temporary folder. On Windows the version being replaced stays beside the new one, with
  ".previous" in its name, until the next update clears it.

To remove it all, delete the plugin and those folders. Settings folders are in %APPDATA% on Windows and in
~/Library/Application Support on a Mac.

## Your rights

Laws such as the GDPR and the CCPA give you rights over personal data held about you. The author holds none from the plugins. For what
GitHub or Hugging Face hold, ask them. For anything you wrote in an issue, you can edit or delete it, or ask for it to be removed.

## Children

The plugins collect no data from anyone, children included.

## Changes and questions

If a plugin ever starts to collect or send anything else, this page will say so before that version is released, and the date
at the top will change. Ask questions by opening an issue on the plugin's GitHub page. Issues are public.
