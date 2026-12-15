/* Tandem landing page — navigation, release notes and downloads */
(function () {
  'use strict';

  var REPO = 'shido275/tandem';
  var REPO_URL = 'https://github.com/' + REPO;
  var RELEASES_URL = REPO_URL + '/releases';
  var ACTIONS_URL = REPO_URL + '/actions/workflows/packages.yml';

  function $(selector, root) {
    return (root || document).querySelector(selector);
  }

  function $all(selector, root) {
    return Array.prototype.slice.call((root || document).querySelectorAll(selector));
  }

  function escapeHtml(value) {
    return String(value == null ? '' : value)
      .replace(/&/g, '&amp;')
      .replace(/</g, '&lt;')
      .replace(/>/g, '&gt;')
      .replace(/"/g, '&quot;')
      .replace(/'/g, '&#39;');
  }

  function formatDate(iso) {
    if (!iso) return '';
    var date = new Date(iso);
    if (isNaN(date.getTime())) return '';
    return date.toLocaleDateString('en-US', { year: 'numeric', month: 'short', day: 'numeric' });
  }

  function formatSize(bytes) {
    var n = Number(bytes) || 0;
    if (n < 1024) return n + ' B';
    var units = ['KB', 'MB', 'GB'];
    var i = -1;
    do {
      n /= 1024;
      i += 1;
    } while (n >= 1024 && i < units.length - 1);
    return n.toFixed(n >= 10 || i === 0 ? 0 : 1) + ' ' + units[i];
  }

  /* Lightweight Markdown renderer for GitHub release notes. */
  function renderInline(text) {
    var s = escapeHtml(text);
    s = s.replace(/`([^`]+)`/g, '<code>$1</code>');
    s = s.replace(/\*\*([^*]+)\*\*/g, '<strong>$1</strong>');
    s = s.replace(/\[([^\]]+)\]\((https?:\/\/[^\s)]+)\)/g, '<a href="$2" target="_blank" rel="noopener">$1</a>');
    s = s.replace(/(^|[\s(])(https?:\/\/[^\s<)]+)/g, '$1<a href="$2" target="_blank" rel="noopener">$2</a>');
    return s;
  }

  function renderMarkdown(markdown) {
    var lines = String(markdown || '').replace(/\r\n/g, '\n').split('\n');
    var html = '';
    var inList = false;

    function closeList() {
      if (inList) {
        html += '</ul>';
        inList = false;
      }
    }

    lines.forEach(function (raw) {
      var line = raw.replace(/\s+$/, '');
      if (!line.trim()) {
        closeList();
        return;
      }

      var heading = line.match(/^(#{1,4})\s+(.*)$/);
      if (heading) {
        closeList();
        var level = Math.min(4, heading[1].length + 1);
        html += '<h' + level + '>' + renderInline(heading[2]) + '</h' + level + '>';
        return;
      }

      var item = line.match(/^\s*[*+-]\s+(.*)$/);
      if (item) {
        if (!inList) {
          html += '<ul>';
          inList = true;
        }
        html += '<li>' + renderInline(item[1]) + '</li>';
        return;
      }

      closeList();
      html += '<p>' + renderInline(line) + '</p>';
    });

    closeList();
    return html;
  }

  function displayName(release) {
    return release.name || release.tag || 'Untitled release';
  }

  function releaseMeta(release) {
    var parts = [];
    if (release.tag) parts.push('<span>' + escapeHtml(release.tag) + '</span>');
    if (release.commit) parts.push('<span>commit ' + escapeHtml(release.commit) + '</span>');
    if (release.published_at) {
      parts.push('<time datetime="' + escapeHtml(release.published_at) + '">' + escapeHtml(formatDate(release.published_at)) + '</time>');
    }
    var count = (release.assets || []).length;
    parts.push('<span>' + count + (count === 1 ? ' file' : ' files') + '</span>');
    return parts.join('');
  }

  function releaseBodyHtml(release) {
    if (release.body && release.body.trim()) {
      return renderMarkdown(release.body);
    }
    return '<p>No release notes were attached to this release.</p>';
  }

  function emptyReleaseState(options) {
    var title = options && options.title ? options.title : 'No releases yet';
    var copy = options && options.copy
      ? options.copy
      : 'The first tagged build will appear here automatically when the release workflow completes.';
    return (
      '<div class="empty-state">' +
      '<h3>' + escapeHtml(title) + '</h3>' +
      '<p>' + escapeHtml(copy) + '</p>' +
      '<a class="btn btn-ghost btn-sm" href="' + RELEASES_URL + '" target="_blank" rel="noopener">Releases on GitHub ↗</a> ' +
      '<a class="btn btn-ghost btn-sm" href="' + ACTIONS_URL + '" target="_blank" rel="noopener">Release workflow ↗</a>' +
      '</div>'
    );
  }

  function loadReleases() {
    return fetch('data/releases.json', { cache: 'no-store' })
      .then(function (response) {
        if (!response.ok) throw new Error('HTTP ' + response.status);
        return response.json();
      })
      .then(function (data) {
        return Array.isArray(data.releases) ? data.releases : [];
      });
  }

  /* Navigation and lightbox */
  function initChrome() {
    var toggle = $('[data-nav-toggle]');
    var nav = $('#site-nav');
    if (toggle && nav) {
      toggle.addEventListener('click', function () {
        var open = nav.classList.toggle('is-open');
        toggle.setAttribute('aria-expanded', open ? 'true' : 'false');
      });
      $all('a', nav).forEach(function (link) {
        link.addEventListener('click', function () {
          nav.classList.remove('is-open');
          toggle.setAttribute('aria-expanded', 'false');
        });
      });
      document.addEventListener('keydown', function (event) {
        if (event.key === 'Escape' && nav.classList.contains('is-open')) {
          nav.classList.remove('is-open');
          toggle.setAttribute('aria-expanded', 'false');
          toggle.focus();
        }
      });
    }

    var ticker = $('.ticker');
    var tickerToggle = $('[data-ticker-toggle]');
    if (ticker && tickerToggle) {
      tickerToggle.addEventListener('click', function () {
        var paused = ticker.classList.toggle('is-paused');
        tickerToggle.setAttribute('aria-pressed', paused ? 'true' : 'false');
        tickerToggle.setAttribute('aria-label', paused ? 'Play highlights ticker' : 'Pause highlights ticker');
      });
    }

    var lightbox = $('#lightbox');
    if (lightbox && typeof lightbox.showModal === 'function') {
      var lightboxImage = $('img', lightbox);
      var lightboxCaption = $('figcaption', lightbox);
      var closeButton = $('.lightbox-close', lightbox);

      $all('[data-lightbox]').forEach(function (trigger) {
        trigger.addEventListener('click', function (event) {
          event.preventDefault();
          lightboxImage.src = trigger.getAttribute('href');
          lightboxImage.alt = trigger.getAttribute('data-caption') || '';
          lightboxCaption.textContent = trigger.getAttribute('data-caption') || '';
          lightbox.showModal();
        });
      });

      if (closeButton) {
        closeButton.addEventListener('click', function () {
          lightbox.close();
        });
      }
      lightbox.addEventListener('click', function (event) {
        if (event.target === lightbox) lightbox.close();
      });
    }
  }

  /* Landing page release notes */
  function initReleaseNotes() {
    var container = $('#release-notes');
    if (!container) return;

    loadReleases()
      .then(function (releases) {
        if (!releases.length) {
          container.innerHTML = emptyReleaseState();
          return;
        }

        var latest = releases[0];
        var older = releases.slice(1);
        var html = '';

        html += '<article class="release-card">';
        html += '<div class="release-meta"><span class="badge">Latest release</span>' + releaseMeta(latest) + '</div>';
        html += '<h3>' + escapeHtml(displayName(latest)) + '</h3>';
        html += '<div class="release-body">' + releaseBodyHtml(latest) + '</div>';
        html += '<div class="release-actions">';
        html += '<a class="btn btn-primary btn-sm" href="downloads.html">Download this release</a>';
        html += '<a class="btn btn-ghost btn-sm" href="' + escapeHtml(latest.url || RELEASES_URL) + '" target="_blank" rel="noopener">Open on GitHub ↗</a>';
        html += '</div></article>';

        if (older.length) {
          html += '<div class="release-list" aria-label="Earlier releases">';
          older.forEach(function (release) {
            html += '<details class="release-item">';
            html += '<summary>';
            html += '<span class="release-tag">' + escapeHtml(displayName(release)) + '</span>';
            html += '<span class="release-date">' + escapeHtml(formatDate(release.published_at)) + '</span>';
            html += '</summary>';
            html += '<div class="release-body">' + releaseBodyHtml(release) + '</div>';
            html += '<div class="release-actions"><a class="btn btn-ghost btn-sm" href="' + escapeHtml(release.url || RELEASES_URL) + '" target="_blank" rel="noopener">Open on GitHub ↗</a></div>';
            html += '</details>';
          });
          html += '</div>';
        }

        container.innerHTML = html;
      })
      .catch(function () {
        container.innerHTML =
          '<div class="empty-state release-error">' +
          '<h3>Release notes could not be loaded</h3>' +
          '<p>The landing page reads release notes from <code>docs/data/releases.json</code>. View the latest notes on GitHub in the meantime.</p>' +
          '<a class="btn btn-ghost btn-sm" href="' + RELEASES_URL + '" target="_blank" rel="noopener">Releases on GitHub ↗</a>' +
          '</div>';
      });
  }

  /* Downloads page */
  var ASSET_MATCHERS = [
    ['windows-exe', /-Windows\.exe$/i],
    ['windows-zip', /-Windows\.zip$/i],
    ['macos-dmg', /-macOS\.dmg$/i],
    ['linux-appimage', /-Linux\.AppImage$/i],
    ['linux-deb', /-Linux\.deb$/i],
    ['linux-rpm', /-Linux\.rpm$/i],
    ['linux-snap', /-Linux\.snap$/i],
    ['linux-arch', /-Linux\.pkg\.tar\.zst$/i],
    ['linux-flatpak', /-Linux\.flatpak$/i],
    ['linux-targz', /-Linux\.tar\.gz$/i],
    ['linux-tarxz', /-Linux\.tar\.xz$/i],
    ['linux-tarbz2', /-Linux\.tar\.bz2$/i],
    ['linux-zip', /-Linux\.zip$/i]
  ];

  var PLATFORM_ASSETS = {
    windows: ['windows-exe', 'windows-zip'],
    macos: ['macos-dmg'],
    linux: [
      'linux-appimage', 'linux-deb', 'linux-rpm', 'linux-arch', 'linux-snap',
      'linux-flatpak', 'linux-targz', 'linux-tarxz', 'linux-tarbz2', 'linux-zip'
    ]
  };

  function mapAssets(assets) {
    var map = {};
    var used = {};
    (assets || []).forEach(function (asset) {
      var name = asset && asset.name ? asset.name : '';
      for (var i = 0; i < ASSET_MATCHERS.length; i += 1) {
        var key = ASSET_MATCHERS[i][0];
        if (!used[key] && ASSET_MATCHERS[i][1].test(name)) {
          map[key] = asset;
          used[key] = true;
          break;
        }
      }
    });
    return map;
  }

  function disableLink(el, disabled) {
    if (disabled) {
      el.removeAttribute('href');
      el.setAttribute('aria-disabled', 'true');
      el.setAttribute('tabindex', '-1');
    } else {
      el.removeAttribute('aria-disabled');
      el.removeAttribute('tabindex');
    }
  }

  function setAssetLinks(release) {
    var assets = release && release.assets ? release.assets : [];
    var map = mapAssets(assets);

    $all('[data-asset]').forEach(function (el) {
      var asset = map[el.getAttribute('data-asset')];
      if (asset && asset.url) {
        el.href = asset.url;
        el.title = 'Download ' + asset.name + ' (' + formatSize(asset.size) + ')';
        disableLink(el, false);
      } else {
        el.removeAttribute('title');
        disableLink(el, true);
      }
    });

    $all('[data-platform-summary]').forEach(function (el) {
      var platform = el.getAttribute('data-platform-summary');
      var keys = PLATFORM_ASSETS[platform] || [];
      var total = keys.length;
      var found = keys.filter(function (key) { return Boolean(map[key]); }).length;
      if (!release) {
        el.textContent = 'Available with the next release.';
      } else if (!found) {
        el.textContent = 'No ' + platform + ' files in ' + release.tag + '.';
      } else if (found === total) {
        el.textContent = found + (found === 1 ? ' file' : ' files') + ' in ' + release.tag;
      } else {
        el.textContent = found + ' of ' + total + ' files in ' + release.tag;
      }
    });

    var commit = release && release.commit ? release.commit : '';
    $all('[data-release-commit]').forEach(function (el) {
      el.textContent = commit || '<commit>';
    });

    $all('[data-release-tag]').forEach(function (el) {
      el.textContent = release && release.tag ? release.tag : 'latest release';
    });

    return map;
  }

  function renderBanner(release) {
    var banner = $('#latest-release-banner');
    if (!banner) return;

    if (!release) {
      banner.innerHTML =
        '<div class="empty-state">' +
        '<h3>No releases published yet</h3>' +
        '<p>Download links will fill in automatically after the first codephrase release completes. You can build Tandem from source today.</p>' +
        '<a class="btn btn-ghost btn-sm" href="' + REPO_URL + '#build-from-source" target="_blank" rel="noopener">Build from source ↗</a> ' +
        '<a class="btn btn-ghost btn-sm" href="' + ACTIONS_URL + '" target="_blank" rel="noopener">Release workflow ↗</a>' +
        '</div>';
      return;
    }

    var count = (release.assets || []).length;
    banner.innerHTML =
      '<div class="latest-pill">' +
      '<span class="badge">Latest release</span>' +
      '<strong>' + escapeHtml(displayName(release)) + '</strong>' +
      '<span class="mono">' + escapeHtml(release.tag || '') + (release.commit ? ' · ' + escapeHtml(release.commit) : '') + '</span>' +
      '<span>' + escapeHtml(formatDate(release.published_at)) + '</span>' +
      '<span class="mono">' + count + (count === 1 ? ' file' : ' files') + '</span>' +
      '<a href="index.html#releases">Release notes →</a>' +
      '</div>';
  }

  function renderAssetList(release) {
    var list = $('#asset-list');
    if (!list) return;

    var assets = release && release.assets ? release.assets.slice() : [];
    if (!release) {
      list.innerHTML =
        '<div class="empty-state">' +
        '<h3>Files will appear here</h3>' +
        '<p>Every asset attached to the latest GitHub release is listed here with its size and direct download link.</p>' +
        '</div>';
      return;
    }

    if (!assets.length) {
      list.innerHTML =
        '<div class="empty-state">' +
        '<h3>No assets in this release</h3>' +
        '<p>Release ' + escapeHtml(release.tag || '') + ' has no attached files yet. Check the GitHub release for details.</p>' +
        '<a class="btn btn-ghost btn-sm" href="' + escapeHtml(release.url || RELEASES_URL) + '" target="_blank" rel="noopener">Open on GitHub ↗</a>' +
        '</div>';
      return;
    }

    var order = ASSET_MATCHERS.map(function (entry) { return entry[0]; });
    var map = mapAssets(assets);
    var ordered = [];
    var seen = [];

    order.forEach(function (key) {
      if (map[key]) {
        ordered.push(map[key]);
        seen.push(map[key]);
      }
    });
    assets.forEach(function (asset) {
      if (seen.indexOf(asset) === -1) ordered.push(asset);
    });

    var html = '';
    ordered.forEach(function (asset) {
      html += '<div class="asset-row">';
      html += '<div><span class="asset-name">' + escapeHtml(asset.name) + '</span><span class="asset-size">' + escapeHtml(formatSize(asset.size)) + '</span></div>';
      html += '<a class="btn btn-ghost" href="' + escapeHtml(asset.url) + '" download>Download</a>';
      html += '</div>';
    });
    list.innerHTML = html;
  }

  function initDownloads() {
    var hasDownloadUi = $('[data-asset]') || $('#asset-list') || $('#latest-release-banner');
    if (!hasDownloadUi) return;

    loadReleases()
      .then(function (releases) {
        var latest = releases.length ? releases[0] : null;
        renderBanner(latest);
        setAssetLinks(latest);
        renderAssetList(latest);
      })
      .catch(function () {
        renderBanner(null);
        setAssetLinks(null);
        var list = $('#asset-list');
        if (list) {
          list.innerHTML =
            '<div class="empty-state release-error">' +
            '<h3>Downloads could not be loaded</h3>' +
            '<p>The downloads page reads <code>docs/data/releases.json</code>. Open the GitHub releases page for the latest files.</p>' +
            '<a class="btn btn-ghost btn-sm" href="' + RELEASES_URL + '" target="_blank" rel="noopener">Releases on GitHub ↗</a>' +
            '</div>';
        }
      });
  }

  initChrome();
  initReleaseNotes();
  initDownloads();
})();
