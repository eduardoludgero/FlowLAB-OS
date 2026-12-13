/**
 * FlowLAB email relay - versao definitiva (mail-1).
 *
 * Requer a Script Property SHARED_SECRET. O POST recebe JSON:
 *   { secret, to, filename, subject, body, csvBase64 }
 */
const BUILD = 'mail-1';

function doPost(e) {
  try {
    const secret = PropertiesService.getScriptProperties().getProperty('SHARED_SECRET');
    const body = JSON.parse((e && e.postData && e.postData.contents) || '{}');

    if (!secret) {
      return json({ ok: false, build: BUILD, error: 'secret-not-set' });
    }
    if (String(body.secret || '') !== secret) {
      return json({ ok: false, build: BUILD, error: 'unauthorized' });
    }

    const to = String(body.to || '').trim();
    if (!/^[^@\s]+@[^@\s]+\.[^@\s]+$/.test(to)) {
      return json({ ok: false, build: BUILD, error: 'invalid recipient' });
    }

    const filename = String(body.filename || 'ensaio.csv').replace(/[^\w.\-]/g, '_');
    const base64 = String(body.csvBase64 || '').replace(/\s+/g, '');
    if (!base64) {
      return json({ ok: false, build: BUILD, error: 'missing csv' });
    }

    const bytes = Utilities.base64Decode(base64);
    const blob = Utilities.newBlob(bytes, 'text/csv', filename);

    MailApp.sendEmail({
      to,
      subject: body.subject || 'Ensaio FlowLAB',
      body: body.body || 'Segue o CSV do ensaio em anexo.',
      attachments: [blob],
      name: 'FlowLAB - UFSC'
    });

    return json({ ok: true, build: BUILD, sentTo: to, filename });
  } catch (err) {
    return json({ ok: false, build: BUILD, error: String(err) });
  }
}

function doGet() {
  return json({ ok: true, build: BUILD, service: 'flowlab-email-relay' });
}

function json(obj) {
  return ContentService
    .createTextOutput(JSON.stringify(obj))
    .setMimeType(ContentService.MimeType.JSON);
}
