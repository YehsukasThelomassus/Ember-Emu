# Security

Please report a vulnerability **privately**: open this repository's **Security** tab and choose **Report a vulnerability**. Don't
open a public issue for it. This is a free-time project, so there is no promised response time.

Worth reporting: a game file, save, mod or network packet that can run code or write outside Ember's folders; a way around
the update check; a problem in how releases are built.

Only the latest release gets fixes. Problems that are also in Fritchii, Lichii or Eden should go to them too.

## How releases are protected

- GitHub builds them from this repository's public code, with every third-party action pinned to an exact commit.
- Each file has a SHA-256 checksum and a build attestation: see
  [Checking your download](README.md#checking-your-download).
- The files are **not code-signed**. Download them only from this repository's releases.
