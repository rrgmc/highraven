# Security policy

## Report a vulnerability

Please do not open a public issue for a vulnerability. Report it in one of these ways:

- **On GitHub:** open the [Security page](https://github.com/rrgmc/highraven/security) of this repository and choose **Report a vulnerability**. Only you and the maintainer can read the report.
- **By email:** write to Rangel Reale (realerangel@gmail.com), with "High Raven security" in the subject.

Say what someone could do with it, how to reproduce it, and which version and system you used. Leave out real tokens, prompts and transcripts.

High Raven is maintained by one person, so an answer can take some days. Please wait for a release with the fix before you publish the details.

## Versions that get fixes

Only the [latest release](https://github.com/rrgmc/highraven/releases/latest) gets security fixes. They come in a new release, and the [changelog](CHANGELOG.md) names them under "Security".

## What to expect of High Raven

- [Security and privacy](docs/design.md#security-and-privacy) says what may leave a computer, who can read what, and what protects the tokens.
- The [security review](docs/security-review.md) has the findings of an earlier review, what became of each, and the decisions behind what was left as it is.

A way around any of these is a vulnerability. The collector is meant for your own network or a private one: that it can be reached after you open its port to the internet is not.
