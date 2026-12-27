// 휴대폰에 보여줄 설정 페이지. 설정 중에는 인터넷이 없으므로 외부 파일을 쓰지 않는다.
#pragma once

const char WEB_PAGE[] = R"HTML(<!DOCTYPE html>
<html lang="ko">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>웨더 스테이션 설정</title>
<style>
*{box-sizing:border-box}
body{margin:0;background:#F4F4EF;color:#1B2733;font:17px/1.5 system-ui,-apple-system,"Noto Sans KR",sans-serif}
main{max-width:440px;margin:0 auto;padding:24px 20px 40px}
[hidden]{display:none!important}
.step{margin:0;color:#1F62A0;font-size:15px;font-weight:600}
h1{margin:4px 0 20px;font-size:24px;line-height:1.35}
p{margin:0 0 16px;overflow-wrap:anywhere}
.hint{color:#55636E;font-size:15px}
.err{color:#A63A12;font-weight:600}
button,input[type=text],input[type=password]{width:100%;min-height:52px;border-radius:12px;font:inherit}
button{border:0;margin-top:12px;padding:12px 16px;background:#1F62A0;color:#FCFCFA;font-weight:600;cursor:pointer}
button.sub{background:#DCE5EB;color:#1B2733}
button:disabled{background:#CBD2D7;color:#45535F}
button:focus-visible,input:focus-visible{outline:3px solid #F2B47A;outline-offset:2px}
.net{display:block;margin:0 0 10px;border:2px solid #CDD5DA;background:#FCFCFA;color:#1B2733;text-align:left}
.net b{display:block;overflow-wrap:anywhere}
.net span{color:#55636E;font-size:15px;font-weight:400}
label{display:block;margin-bottom:14px}
input[type=text],input[type=password]{display:block;margin-top:4px;padding:10px 14px;border:2px solid #8A98A3;background:#FCFCFA;color:inherit}
input[readonly]{background:#E9EDEF}
.check{display:flex;align-items:center;gap:10px}
.check input{width:24px;height:24px;margin:0}
.ip{font-size:30px;font-weight:700;margin:0 0 16px}
</style>
</head>
<body>
<main>
<p class="step">테스트 1 · Wi-Fi 접속</p>

<section id="list" hidden>
<h1>집 Wi-Fi 선택</h1>
<p id="listInfo" class="hint" role="status"></p>
<div id="nets"></div>
<button id="rescan" class="sub">다시 검색</button>
<button id="manual" class="sub">목록에 없음, 직접 입력</button>
</section>

<section id="form" hidden>
<h1 id="formTitle">비밀번호 입력</h1>
<form id="wifiForm">
<label>Wi-Fi 이름<input type="text" id="ssid" maxlength="32" autocapitalize="off" autocorrect="off" autocomplete="off" spellcheck="false" required></label>
<label id="passRow">비밀번호<input type="password" id="pass" maxlength="63" autocapitalize="off" autocorrect="off" autocomplete="off" spellcheck="false"></label>
<label class="check" id="showRow"><input type="checkbox" id="show">비밀번호 표시</label>
<p id="formErr" class="err" role="alert"></p>
<button type="submit" id="submit">연결하기</button>
<button type="button" id="back" class="sub">이전</button>
</form>
</section>

<section id="wait" hidden>
<h1>연결하는 중</h1>
<p id="waitText" role="status"></p>
<p class="hint">최대 30초 걸립니다. 휴대폰의 Wi-Fi가 잠시 끊길 수 있습니다.</p>
</section>

<section id="done" hidden>
<h1>연결됐습니다</h1>
<p id="doneText"></p>
<p class="hint">새 접속 주소</p>
<p class="ip" id="ip"></p>
<p id="next"></p>
<button id="change" class="sub">다른 Wi-Fi로 바꾸기</button>
<button id="forget" class="sub">저장된 Wi-Fi 지우기</button>
</section>
</main>

<script>
const $ = id => document.getElementById(id);
const ERRORS = {
  password: '비밀번호가 맞지 않는 것 같습니다. 다시 확인하세요.',
  notfound: 'Wi-Fi를 찾을 수 없습니다. 이름과 공유기의 2.4GHz 설정을 확인하세요.',
  timeout: '시간 안에 연결하지 못했습니다. 공유기와 가까운 곳에서 다시 시도하세요.'
};
let apName = 'WeatherStation';
let run = 0;  // 화면이 바뀌면 이전 화면의 반복 조회를 멈추기 위한 번호

function show(id) {
  for (const s of document.querySelectorAll('section')) s.hidden = s.id !== id;
  scrollTo(0, 0);
  return ++run;
}
const sleep = ms => new Promise(r => setTimeout(r, ms));

async function api(path, data) {
  const abort = new AbortController();
  const timer = setTimeout(() => abort.abort(), 4000);
  try {
    const res = await fetch('/api/' + path, {
      method: data ? 'POST' : 'GET',
      body: data ? new URLSearchParams(data) : undefined,
      signal: abort.signal
    });
    const body = await res.json();
    if (!res.ok) throw Object.assign(new Error(body.message), {fromDevice: true});
    return body;
  } finally {
    clearTimeout(timer);
  }
}
const messageOf = e => e.fromDevice ? e.message : '본체와 통신하지 못했습니다. ' + apName + ' Wi-Fi 연결을 확인하세요.';

function signalText(rssi) {
  return '신호 ' + (rssi >= -60 ? '강함' : rssi >= -75 ? '보통' : '약함');
}

async function openList(rescan) {
  const me = show('list');
  $('nets').replaceChildren();
  $('listInfo').textContent = '주변 Wi-Fi를 찾는 중입니다.';
  $('rescan').disabled = true;
  try {
    if (rescan) await api('scan', {start: 1});
  } catch (e) {
    if (me !== run) return;
    $('listInfo').textContent = messageOf(e);
    $('rescan').disabled = false;
    return;
  }
  let failures = 0;
  while (me === run) {
    try {
      const r = await api('networks');
      if (me !== run) return;
      failures = 0;
      if (!r.scanning) {
        drawNetworks(r.networks);
        break;
      }
    } catch (e) {
      if (me !== run) return;
      if (++failures >= 5) {
        $('listInfo').textContent = messageOf(e);
        break;
      }
    }
    await sleep(1000);
  }
  if (me === run) $('rescan').disabled = false;
}

function drawNetworks(nets) {
  $('listInfo').textContent = nets.length
    ? '5GHz Wi-Fi는 보이지 않을 수 있습니다. 2.4GHz를 선택하세요.'
    : '찾은 Wi-Fi가 없습니다. 공유기의 2.4GHz 설정을 확인하고 다시 검색하세요.';
  nets.sort((a, b) => b.rssi - a.rssi);
  $('nets').replaceChildren(...nets.map(n => {
    const button = document.createElement('button');
    const name = document.createElement('b');
    const info = document.createElement('span');
    button.className = 'net';
    name.textContent = n.ssid;
    info.textContent = signalText(n.rssi) + (n.secured ? '' : ' · 비밀번호 없음');
    button.append(name, info);
    button.onclick = () => openForm(n.ssid, n.secured);
    return button;
  }));
}

function openForm(ssid, secured, error) {
  show('form');
  const manual = ssid === null;
  $('formTitle').textContent = manual ? 'Wi-Fi 직접 입력' : secured ? '비밀번호 입력' : 'Wi-Fi 연결';
  $('ssid').readOnly = !manual;
  if (manual || $('ssid').value !== ssid) $('pass').value = '';
  $('ssid').value = manual ? '' : ssid;
  if (!secured) $('pass').value = '';
  $('pass').required = secured && !manual;
  $('passRow').hidden = $('showRow').hidden = !secured;
  $('formErr').textContent = error || '';
  $('submit').disabled = false;
  if (manual) $('ssid').focus(); else if (secured) $('pass').focus();
}

$('wifiForm').onsubmit = async event => {
  event.preventDefault();
  const ssid = $('ssid').value, password = $('pass').value;
  const secured = !$('passRow').hidden;
  if (new TextEncoder().encode(ssid).length > 32) {
    $('formErr').textContent = 'Wi-Fi 이름이 너무 깁니다.';
    return;
  }
  if (password && password.length < 8) {
    $('formErr').textContent = '비밀번호는 8자 이상입니다.';
    return;
  }
  $('formErr').textContent = '';
  $('submit').disabled = true;
  try {
    await api('connect', {ssid, password});
    waitForResult(ssid, secured);
  } catch (e) {
    $('formErr').textContent = messageOf(e);
    $('submit').disabled = false;
  }
};

async function waitForResult(ssid, secured) {
  const me = show('wait');
  $('waitText').textContent = ssid + '에 연결하고 있습니다.';
  let failures = 0;
  while (me === run) {
    await sleep(1000);
    try {
      const s = await api('status');
      if (me !== run) return;
      failures = 0;
      $('waitText').textContent = ssid + '에 연결하고 있습니다.';
      if (s.state === 'connected') return openDone(s);
      if (s.state === 'failed') return openForm(ssid, secured, ERRORS[s.error]);
      if (s.state === 'idle') return openList(false);
    } catch (e) {
      // 연결 중에는 본체의 채널이 바뀌어 통신이 끊길 수 있으므로 계속 다시 묻는다.
      if (++failures === 5) {
        $('waitText').textContent = '본체와 연결이 끊겼습니다. 휴대폰을 ' + apName + ' Wi-Fi에 다시 연결하면 결과가 표시됩니다.';
      }
    }
  }
}

function openDone(s) {
  show('done');
  $('doneText').textContent = s.ssid + ' · ' + signalText(s.rssi);
  $('ip').textContent = 'http://' + s.ip;
  $('next').textContent = s.ap
    ? '주소를 적어 두세요. ' + apName + ' Wi-Fi는 연결 1분 뒤 꺼집니다. 휴대폰을 집 Wi-Fi로 바꾼 뒤 이 주소로 다시 들어올 수 있습니다.'
    : '집 Wi-Fi를 통해 접속했습니다.';
}

$('rescan').onclick = () => openList(true);
$('manual').onclick = () => openForm(null, true);
$('back').onclick = () => openList(false);
$('change').onclick = () => openList(true);
$('show').onchange = () => { $('pass').type = $('show').checked ? 'text' : 'password'; };
$('forget').onclick = async () => {
  if (!confirm('저장된 Wi-Fi를 지우고 처음 설정으로 돌아갈까요?')) return;
  try {
    await api('forget', {confirm: 1});
    show('wait');
    $('waitText').textContent = '지웠습니다. 휴대폰을 ' + apName + ' Wi-Fi에 연결하고 http://192.168.4.1 을 여세요.';
  } catch (e) {
    $('next').textContent = messageOf(e);
  }
};

(async () => {
  try {
    const s = await api('status');
    apName = s.apName;
    if (s.state === 'connected') return openDone(s);
    if (s.state === 'connecting') return waitForResult(s.ssid, true);
    if (s.state === 'failed') return openForm(s.ssid, true, ERRORS[s.error]);
  } catch (e) { /* 목록 화면에서 다시 시도하고 오류를 보여준다. */ }
  openList(false);
})();
</script>
</body>
</html>
)HTML";
