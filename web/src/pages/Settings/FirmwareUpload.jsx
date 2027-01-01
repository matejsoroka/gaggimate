import { useCallback, useState } from 'preact/hooks';
import { Trans, useLingui } from '@lingui/react/macro';
import { Spinner } from '../../components/Spinner.jsx';

const RESTART_WAIT_MS = 20000;

// fetch() reports no upload progress, XMLHttpRequest does.
function uploadFirmware(file, onProgress) {
  return new Promise((resolve, reject) => {
    const xhr = new XMLHttpRequest();
    xhr.open('POST', '/api/firmware');
    xhr.setRequestHeader('Content-Type', 'application/octet-stream');
    xhr.upload.onprogress = e => {
      if (e.lengthComputable) onProgress(Math.round((e.loaded * 100) / e.total));
    };
    xhr.onload = () =>
      xhr.status === 200 ? resolve() : reject(new Error(xhr.responseText || `HTTP ${xhr.status}`));
    xhr.onerror = () => reject(new Error());
    xhr.send(file);
  });
}

export function FirmwareUpload({ fileName }) {
  const { t } = useLingui();
  const [file, setFile] = useState(null);
  const [state, setState] = useState('idle'); // idle | uploading | restarting
  const [progress, setProgress] = useState(0);
  const [error, setError] = useState('');

  const onUpload = useCallback(async () => {
    setError('');
    setProgress(0);
    setState('uploading');
    try {
      await uploadFirmware(file, setProgress);
      setState('restarting');
      setTimeout(() => window.location.reload(), RESTART_WAIT_MS);
    } catch (e) {
      setError(e.message || t`The connection to the display was lost`);
      setState('idle');
    }
  }, [file, t]);

  return (
    <div className='border-base-content/5 mt-6 space-y-3 border-t pt-6'>
      <label htmlFor='firmwareFile' className='block text-sm font-medium'>
        <Trans>Install display firmware from a file</Trans>
      </label>
      <p className='text-sm opacity-70'>
        <Trans>
          Choose a {fileName} file. Your profiles and shot history are kept. Do not switch the
          machine off during the update.
        </Trans>
      </p>
      <div className='flex flex-wrap items-center gap-2'>
        <input
          id='firmwareFile'
          type='file'
          accept='.bin'
          className='file-input file-input-bordered grow'
          disabled={state !== 'idle'}
          onChange={e => {
            setFile(e.currentTarget.files[0] ?? null);
            setError('');
          }}
        />
        <button
          type='button'
          className='btn btn-secondary'
          disabled={!file || state !== 'idle'}
          onClick={onUpload}
        >
          <Trans>Install</Trans>
        </button>
      </div>
      {state !== 'idle' && (
        <div role='status' className='flex items-center gap-2 text-sm'>
          <Spinner size={4} />
          {state === 'uploading' ? (
            <Trans>Installing: {progress}%</Trans>
          ) : (
            <Trans>Installed. The display is restarting, this page reloads by itself.</Trans>
          )}
        </div>
      )}
      {error && (
        <div role='alert' className='alert alert-error'>
          <span>
            <Trans>The firmware was not installed: {error}</Trans>
          </span>
        </div>
      )}
    </div>
  );
}
