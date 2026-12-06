// Runs the Electron (TypeScript) exporter on a project folder:
//   npx tsx ../rennode-native/tests/golden/export_run.mts <projectDir> <sdkDir>
// Pair with build\tests\export_run.exe on a second copy, then compare with export_compare.mjs.
import fs from 'fs';
import path from 'path';
import { exportRenpyProjectFolder } from '../../../rennode-studio/core/renpyExporter';
import { detectRenpySdk } from '../../../rennode-studio/core/renpySdk';
import { normalizeProject } from '../../../rennode-studio/shared/projectDefaults';

const [projectDir, sdkDir] = process.argv.slice(2);
const project = normalizeProject(JSON.parse(fs.readFileSync(path.join(projectDir, 'project.json'), 'utf-8'))).project;
const sdk = detectRenpySdk(sdkDir);
if (!sdk.found) throw new Error('SDK not found');
const r = exportRenpyProjectFolder(project, projectDir, sdk);
console.log(`exported ${r.filesWritten.length} items`);
