# Source architecture

- Keep factory preset values in the JUCE-independent factory bank and apply them through APVTS for both editor selection and host programs, so one definition controls sound and automated tests.
- Keep the play surface and settings controls alive when changing tabs, so parameter attachments and saved chords are not recreated.
