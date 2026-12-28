class Fragfx < Formula
  desc "Make movies from CS:GO demos"
  homepage "https://yarikleto.github.io/fragfx/"
  url "https://github.com/yarikleto/fragfx/releases/download/v0.13.0/fragfx-cli-0.13.0-macos.tar.gz"
  version "0.13.0"
  sha256 "e0f59e92c8d59b4877b8b1b8678b69b926100f9969f4503599a15f457f202d97"
  license "MIT"

  depends_on "ffmpeg"
  depends_on :macos

  def install
    libexec.install "fragfx", "libafx.dylib"
    bin.install_symlink libexec/"fragfx"
    prefix.install "THIRD-PARTY-LICENSES.txt"
  end

  test do
    assert_match version.to_s, shell_output("#{bin}/fragfx --version")
  end
end
