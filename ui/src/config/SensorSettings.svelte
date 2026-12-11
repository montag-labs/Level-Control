<script>
  import { onMount } from 'svelte';
  import { adminFetch } from '../adminAuth.js';
  import { showNotice } from '../dialogStore.js';
  import FieldLabel from '../FieldLabel.svelte';
  import { createTranslator } from '../i18n.js';
  import SensorSchema from '../SensorSchema.svelte';
  import ConfigPanel from './ConfigPanel.svelte';
  import { LIMITS } from './helpers.js';

  let { data = $bindable(), loadConfig, lang = 'de', onDirtyStateChange = () => {} } = $props();
  const t = $derived(createTranslator(lang));

  const UNITS = [
    { value: 'seconds', key: 'unitSeconds', seconds: 1 },
    { value: 'minutes', key: 'unitMinutes', seconds: 60 },
    { value: 'hours', key: 'unitHours', seconds: 3600 },
    { value: 'days', key: 'unitDays', seconds: 86400 }
  ];
  const SENSOR_TYPES = [
    { value: 'rcwl1670', key: 'typeUltrasonic' },
    { value: 'vl53l1x', key: 'typeToF' }
  ];

  const TOF_ROI_OPTIONS = [
    { value: 16, key: 'roiFull' },
    { value: 8, key: 'roiMedium' },
    { value: 4, key: 'roiNarrow' }
  ];

  const TOF_SHIFT_KEYS = ['roiShiftCenter', 'roiShiftA', 'roiShiftB', 'roiShiftC', 'roiShiftD'];

  let sensorType = $state('rcwl1670');
  let tofRoiSize = $state('16');
  let tofRoiShift = $state('0');
  let tofDistanceMode = $state('0');
  let tofTimingBudgetMs = $state('100');
  let waterLevel = $state('0');
  let offset = $state('0');
  let height = $state('95');
  let intervalValue = $state('5');
  let intervalUnit = $state('seconds');
  let dirty = $state(false);
  let saving = $state(false);
  let intervalChecked = $state(false);
  let laserText = $state('');

  const intervalSeconds = $derived.by(() => {
    const value = Number(intervalValue);
    const unit = UNITS.find((entry) => entry.value === intervalUnit)?.seconds || 1;
    return Number.isFinite(value) && value > 0 ? Math.round(value * unit) : 0;
  });
  const tofRangeSum = $derived((Number(height) || 0) + (Number(offset) || 0));
  const tofRangeExceeded = $derived(sensorType === 'vl53l1x' && tofRangeSum > LIMITS.tofMaxRangeCm);
  const liveNumber = (value, digits) => (Number.isFinite(value) ? value.toLocaleString(lang === 'en' ? 'en-US' : 'de-DE', { minimumFractionDigits: digits, maximumFractionDigits: digits }) : '–');
  const liveDistance = $derived(liveNumber(data.rohdistanz, 2));
  const liveLevel = $derived(liveNumber(data.salzstandCm, 1));
  const livePercent = $derived(liveNumber(data.salzstandPercent, 1));
  const intervalError = $derived(intervalChecked && intervalSeconds < LIMITS.minSampleSeconds);

  function setIntervalFromSeconds(totalSeconds) {
    const seconds = Math.max(LIMITS.minSampleSeconds, Number(totalSeconds) || LIMITS.minSampleSeconds);
    const unit = [...UNITS].reverse().find((entry) => seconds % entry.seconds === 0) || UNITS[0];
    intervalUnit = unit.value;
    intervalValue = String(seconds / unit.seconds);
  }

  // Gerätewerte übernehmen, solange der Benutzer nichts bearbeitet hat.
  $effect(() => {
    if (dirty) return;
    sensorType = data.sensorType || 'rcwl1670';
    tofRoiSize = String(data.tofRoiSize || 16);
    tofRoiShift = String(data.tofRoiShift || 0);
    tofDistanceMode = String(data.tofDistanceMode || 0);
    tofTimingBudgetMs = String(data.tofTimingBudgetMs || 100);
    waterLevel = String(Math.round((data.waterLevelCm || 0) * 10) / 10);
    offset = String(data.offset ?? '');
    height = String(data.behaelterhoehe ?? '');
    if (data.sampleIntervalSeconds) {
      setIntervalFromSeconds(data.sampleIntervalSeconds);
    }
  });

  $effect(() => {
    onDirtyStateChange(dirty);
  });

  // Laser-Version (nur VL53L1X): Register-ID oder Klartext aus dem Backend einordnen.
  $effect(() => {
    if (sensorType !== 'vl53l1x') {
      laserText = '';
      return;
    }
    let cancelled = false;
    fetch('/api/laser-version')
      .then((response) => response.json())
      .then((payload) => {
        if (cancelled) return;
        if (!payload?.version) {
          laserText = t('config.sensor.laserNotDetected');
          return;
        }
        const version = String(payload.version).toUpperCase();
        if (version === '0XC0' || version === '0XEE' || version === 'VL53L0X') {
          laserText = t('config.sensor.laserValid', { name: 'VL53L0X' });
        } else if (version === '0X010F' || version === '0XEA' || version === 'VL53L1X') {
          laserText = t('config.sensor.laserValid', { name: 'VL53L1X' });
        } else {
          laserText = t('config.sensor.laserUnknown', { value: payload.version });
        }
      })
      .catch(() => {
        if (!cancelled) laserText = t('config.sensor.laserReadError');
      });
    return () => { cancelled = true; };
  });

  // Rohwerte des Sensors verwenden: auch schwache Messungen, die als "Sensorfehler" angezeigt werden.
  async function takeWaterLevel() {
    let distanceCm = NaN;
    try {
      if (sensorType === 'vl53l1x') {
        const diag = await (await fetch('/api/sensor-diag', { cache: 'no-store' })).json();
        const values = (diag.samples || []).filter((s) => s.ready && (s.status === 0 || s.status === 2))
          .map((s) => s.mm).sort((a, b) => a - b);
        if (values.length >= 3) distanceCm = values[Math.floor(values.length / 2)] / 10;
      } else if (data.sensorValid) {
        distanceCm = data.rohdistanz * 100;
      }
    } catch (_) { /* Hinweis folgt */ }
    // Tatsaechliche Hoehe ueber dem Boden; der Offset verschiebt nur die Anzeige.
    const level = Math.round((Number(height) - distanceCm) * 10) / 10;
    if (!(level > 0 && level < Number(height))) {
      showNotice('error', t('config.sensor.waterNoValue'));
      return;
    }
    waterLevel = String(level);
    dirty = true;
  }

  async function save() {
    if (saving) return false;
    intervalChecked = true;
    if (intervalSeconds < LIMITS.minSampleSeconds) {
      showNotice('error', t('config.sensor.intervalSaveError'));
      return false;
    }
    const tankHeight = Number(height);
    if (!(tankHeight >= LIMITS.minTankHeightCm && tankHeight <= LIMITS.maxTankHeightCm)) {
      showNotice('error', t('config.sensor.heightRange', { min: LIMITS.minTankHeightCm, max: LIMITS.maxTankHeightCm }));
      return false;
    }
    if (!(Math.abs(Number(offset)) <= LIMITS.maxOffsetCm)) {
      showNotice('error', t('config.sensor.offsetRange', { max: LIMITS.maxOffsetCm }));
      return false;
    }

    const water = Number(waterLevel) || 0;
    if (!(water >= 0 && water < tankHeight)) {
      showNotice('error', t('config.sensor.waterRange'));
      return false;
    }

    saving = true;
    try {
      const response = await adminFetch('/api/config', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ behaelterhoehe: tankHeight, offset: Number(offset), sampleIntervalSeconds: intervalSeconds, sensorType, tofRoiSize: Number(tofRoiSize), tofRoiShift: Number(tofRoiShift), tofDistanceMode: Number(tofDistanceMode), tofTimingBudgetMs: Number(tofTimingBudgetMs), waterLevelCm: water })
      });
      if (!response.ok) {
        showNotice('error', t('config.sensor.saveFailed'));
        return false;
      }
      showNotice('success', t('config.sensor.saved'));
      data = { ...data, waterLevelCm: water, behaelterhoehe: tankHeight, offset: Number(offset), sampleIntervalSeconds: intervalSeconds, sensorType, tofRoiSize: Number(tofRoiSize), tofRoiShift: Number(tofRoiShift), tofDistanceMode: Number(tofDistanceMode), tofTimingBudgetMs: Number(tofTimingBudgetMs) };
      intervalChecked = false;
      dirty = false;
      loadConfig();  // wirksame Nachfuellschwelle neu holen
      return true;
    } catch (_) {
      showNotice('error', t('config.sensor.saveFailed'));
      return false;
    } finally {
      saving = false;
    }
  }

  function discard() {
    intervalChecked = false;
    dirty = false;
    loadConfig();
  }

  onMount(() => { loadConfig(); });
</script>

<ConfigPanel {t} title={t('config.sensor.title')} {dirty} {saving} onsave={save} ondiscard={discard} onedit={() => { dirty = true; }}>
  <label class="field-row">
    <span>{t('config.sensor.hardware')}</span>
    <select bind:value={sensorType} disabled>
      {#each SENSOR_TYPES as option}
        <option value={option.value}>{t(`config.sensor.${option.key}`)}</option>
      {/each}
    </select>
  </label>

  {#if sensorType === 'vl53l1x'}
    <div class="field-row">
      <span>{t('config.sensor.laserVersion')}</span>
      <span>{laserText}</span>
    </div>

    <label class="field-row">
      <span>{t('config.sensor.roi')}</span>
      <select bind:value={tofRoiSize}>
        {#each TOF_ROI_OPTIONS as option}
          <option value={String(option.value)}>{t(`config.sensor.${option.key}`)}</option>
        {/each}
      </select>
    </label>
    <p class="helper-text field-help">{t('config.sensor.roiHint')}</p>

    <label class="field-row">
      <span>{t('config.sensor.roiShift')}</span>
      <select bind:value={tofRoiShift} disabled={tofRoiSize === '16'}>
        {#each TOF_SHIFT_KEYS as key, index}
          <option value={String(index)}>{t(`config.sensor.${key}`)}</option>
        {/each}
      </select>
    </label>
    <p class="helper-text field-help">{t('config.sensor.roiShiftHint')}</p>

    <label class="field-row">
      <span>{t('config.sensor.distanceMode')}</span>
      <select bind:value={tofDistanceMode}>
        <option value="0">{t('config.sensor.modeShort')}</option>
        <option value="1">{t('config.sensor.modeMedium')}</option>
        <option value="2">{t('config.sensor.modeLong')}</option>
      </select>
    </label>

    <label class="field-row">
      <span>{t('config.sensor.timingBudget')}</span>
      <select bind:value={tofTimingBudgetMs}>
        <option value="100">100 ms</option>
        <option value="200">200 ms</option>
      </select>
    </label>
    <p class="helper-text field-help">{t('config.sensor.timingHint')}</p>
  {/if}

  <label class="field-row">
    <span>{t('config.sensor.offset')}</span>
    <input class="sensor-fixed-width" type="number" min={-LIMITS.maxOffsetCm} max={LIMITS.maxOffsetCm} bind:value={offset} />
  </label>

  <label class="field-row">
    <span>{t('config.sensor.height')}</span>
    <input class="sensor-fixed-width" type="number" min={LIMITS.minTankHeightCm} max={LIMITS.maxTankHeightCm} bind:value={height} />
  </label>

  {#if tofRangeExceeded}
    <p class="field-error" role="alert">{t('config.sensor.tofRangeWarning', { sum: Math.round(tofRangeSum), max: LIMITS.tofMaxRangeCm })}</p>
  {/if}

  <div class="field-row">
    <span>{t('config.sensor.waterLevel')}</span>
    <span class="field-control field-control--inline">
      <input class="sensor-fixed-width" type="number" min="0" step="0.1" aria-label={t('config.sensor.waterLevel')} bind:value={waterLevel} />
      <button type="button" class="secondary-sm" onclick={takeWaterLevel}>{t('config.sensor.waterTake')}</button>
    </span>
  </div>
  <p class="helper-text field-help">{t('config.sensor.waterHint')}</p>

  <label class="field-row field-row--top-align">
    <span><FieldLabel text={t('config.sensor.sampleRate')} required={true} /></span>
    <div class="field-control field-control--inline sensor-inline-width">
      <input
        type="number"
        min="1"
        step="1"
        bind:value={intervalValue}
        aria-required="true"
        aria-invalid={intervalError}
        class:input-invalid={intervalError}
        onblur={() => { intervalChecked = true; }}
      />
      <select bind:value={intervalUnit} onblur={() => { intervalChecked = true; }}>
        {#each UNITS as unit}
          <option value={unit.value}>{t(`config.sensor.${unit.key}`)}</option>
        {/each}
      </select>
      {#if intervalError}
        <p class="field-error field-error--inline">{t('config.sensor.intervalTooSmall')}</p>
      {:else}
        <p class="helper-text field-help">{t('config.sensor.minRateHint')}</p>
      {/if}
    </div>
  </label>

  <div class="field-row">
    <span>{t('config.sensor.liveValue')}</span>
    <span>
      {#if data.sensorValid === false}
        {t('config.sensor.liveInvalid')}
      {:else}
        {liveDistance} m · {liveLevel} cm ({livePercent} %)
      {/if}
    </span>
  </div>
  <p class="helper-text field-help">{t('config.sensor.liveHint')}</p>

  <SensorSchema sensorType={sensorType} note={t('config.sensor.sketchNote')} />

  <button class="primary" onclick={save}>{t('config.common.save')}</button>
</ConfigPanel>
