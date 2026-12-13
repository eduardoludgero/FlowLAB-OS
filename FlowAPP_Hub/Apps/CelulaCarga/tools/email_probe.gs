/**
 * FlowLAB email relay - probe temporario (probe-2).
 *
 * Substitua o conteudo do Apps Script por este arquivo, implante uma nova versao
 * e rode o test_email.ps1. Ele NAO envia e-mail e NAO autentica: serve para provar
 * qual projeto/deployment esta respondendo e o que chegou no POST.
 */
const BUILD = 'probe-2';

function doGet() {
  const props = PropertiesService.getScriptProperties();
  const secret = props.getProperty('SHARED_SECRET') || '';
  return json({
    ok: true,
    build: BUILD,
    scriptId: ScriptApp.getScriptId(),
    propertyKeys: props.getKeys(),
    secretSet: secret.length > 0,
    secretLength: secret.length
  });
}

function doPost(e) {
  let body = {};
  try {
    body = JSON.parse((e && e.postData && e.postData.contents) || '{}');
  } catch (err) {
    body = {};
  }

  const props = PropertiesService.getScriptProperties();
  const expected = props.getProperty('SHARED_SECRET') || '';
  const got = String(body.secret || '');

  return json({
    ok: true,
    build: BUILD,
    scriptId: ScriptApp.getScriptId(),
    propertyKeys: props.getKeys(),
    keys: Object.keys(body),
    expectedLength: expected.length,
    gotLength: got.length,
    equal: expected === got,
    expectedHash: hash(expected),
    gotHash: hash(got)
  });
}

function hash(value) {
  const bytes = Utilities.computeDigest(Utilities.DigestAlgorithm.SHA_256, value);
  return bytes.map(function (b) {
    const v = (b < 0 ? b + 256 : b).toString(16);
    return v.length === 1 ? '0' + v : v;
  }).join('');
}

function json(obj) {
  return ContentService
    .createTextOutput(JSON.stringify(obj))
    .setMimeType(ContentService.MimeType.JSON);
}
