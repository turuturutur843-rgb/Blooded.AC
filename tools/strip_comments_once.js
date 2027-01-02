const fs = require('node:fs');
const path = require('node:path');

const roots = ['src', 'launcher', 'plugin-template', 'server', 'tools', '.github/workflows'];
const extensions = new Set(['.cpp', '.hpp', '.h', '.c', '.cc', '.cxx', '.cs', '.java', '.py', '.sh', '.ps1', '.bat', '.cmd', '.yml', '.yaml', '.cmake', '.mk', '.gradle', '.html', '.js', '.css', '.shader', '.s', '.asm', '.xml']);
const explicitNames = new Set(['CMakeLists.txt', 'Dockerfile', 'Caddyfile.example', 'Makefile', 'Android.mk', 'Application.mk']);
const keepNotice = value => /(SPDX-License-Identifier|copyright|all rights reserved|licensed under|permission is hereby granted|apache license|gnu general public license|redistribution and use in source and binary forms)/i.test(value);
const blank = value => value.replace(/[^\r\n]/g, '');

function scan(source, options = {}) {
    let output = '';
    let index = 0;
    let line = 1;
    let lineStart = 0;
    const length = source.length;
    const updatePosition = (start, end) => {
        for (let cursor = start; cursor < end; cursor++) {
            if (source[cursor] === '\n') {
                line++;
                lineStart = cursor + 1;
            }
        }
    };

    while (index < length) {
        if (options.hash && source.startsWith('#!', index) && source.slice(lineStart, index).trim() === '' && line === 1) {
            let end = source.indexOf('\n', index);
            if (end < 0) end = length;
            output += source.slice(index, end);
            index = end;
            continue;
        }

        if (options.powershell && source.startsWith('<#', index)) {
            const found = source.indexOf('#>', index + 2);
            const end = found < 0 ? length : found + 2;
            const comment = source.slice(index, end);
            output += keepNotice(comment) ? comment : blank(comment);
            updatePosition(index, end);
            index = end;
            continue;
        }

        if (options.block && source.startsWith('/*', index)) {
            const found = source.indexOf('*/', index + 2);
            const end = found < 0 ? length : found + 2;
            const comment = source.slice(index, end);
            output += keepNotice(comment) ? comment : ' ' + blank(comment);
            updatePosition(index, end);
            index = end;
            continue;
        }

        if (options.line && source.startsWith('//', index)) {
            let end = source.indexOf('\n', index);
            if (end < 0) end = length;
            const comment = source.slice(index, end);
            output += keepNotice(comment) ? comment : blank(comment);
            index = end;
            continue;
        }

        if (options.rawCpp) {
            const prefix = source.slice(index).match(/^(?:u8|u|U|L)?R"/);
            if (prefix) {
                const delimiterStart = index + prefix[0].length;
                const opening = source.indexOf('(', delimiterStart);
                if (opening >= 0 && opening - delimiterStart <= 16) {
                    const delimiter = source.slice(delimiterStart, opening);
                    const terminator = ')' + delimiter + '"';
                    const found = source.indexOf(terminator, opening + 1);
                    const end = found < 0 ? length : found + terminator.length;
                    output += source.slice(index, end);
                    updatePosition(index, end);
                    index = end;
                    continue;
                }
            }
        }

        if (options.powershellString && source[index] === '@' && (source[index + 1] === '"' || source[index + 1] === "'")) {
            const quote = source[index + 1];
            const terminator = quote + '@';
            const start = index;
            index += 2;
            output += source.slice(start, index);
            let end = length;
            for (let cursor = index; cursor < length;) {
                let newline = source.indexOf('\n', cursor);
                if (newline < 0) newline = length;
                const row = source.slice(cursor, newline);
                const found = row.indexOf(terminator);
                if (found >= 0 && row.slice(0, found).trim() === '') {
                    end = cursor + found + 2;
                    break;
                }
                cursor = newline < length ? newline + 1 : length;
            }
            output += source.slice(index, end);
            updatePosition(index, end);
            index = end;
            continue;
        }

        const quote = source[index];
        const backtick = String.fromCharCode(96);
        if (options.quote && (quote === "'" || quote === '"' || (options.backtick && quote === backtick))) {
            const start = index;
            const triple = options.triple && source.startsWith(quote.repeat(3), index);
            const delimiter = triple ? quote.repeat(3) : quote;
            const verbatim = options.verbatim && quote === '"' && source[start - 1] === '@';
            output += delimiter;
            index += delimiter.length;

            while (index < length) {
                if (triple && source.startsWith(delimiter, index)) {
                    output += delimiter;
                    index += delimiter.length;
                    break;
                }
                if (!triple && source[index] === quote) {
                    if (verbatim && source[index + 1] === '"') {
                        output += '"';
                        index += 2;
                        continue;
                    }
                    output += source[index++];
                    break;
                }
                if (source[index] === '\\' && !verbatim && !options.backtickEscape && index + 1 < length) {
                    output += source[index++] + source[index++];
                    continue;
                }
                if (source[index] === '\n') {
                    line++;
                    lineStart = index + 1;
                }
                output += source[index++];
            }
            continue;
        }

        if (options.hash && source[index] === '#') {
            const previous = index ? source[index - 1] : '\n';
            const first = source.slice(lineStart, index).trim() === '';
            let comment = false;
            if (options.hash === 'python' || options.hash === 'powershell') comment = true;
            else if (options.hash === 'shell' || options.hash === 'batch') comment = first || /\\s|[;&|(){}]/.test(previous);
            else comment = first || /\\s/.test(previous);

            if (comment) {
                let end = source.indexOf('\n', index);
                if (end < 0) end = length;
                const value = source.slice(index, end);
                const directive = (line === 1 && value.startsWith('#!')) || /coding[:=]\\s*[-\\w.]+/.test(value) || /^#\\s*(syntax|escape)=/i.test(value);
                output += directive || keepNotice(value) ? value : blank(value);
                index = end;
                continue;
            }
        }

        if (source[index] === '\n') {
            line++;
            lineStart = index + 1;
        }
        output += source[index++];
    }

    return output;
}

function stripComments(source, file) {
    const extension = path.extname(file).toLowerCase();
    if (extension === '.html') {
        let output = '';
        let index = 0;
        while (index < source.length) {
            if (source.startsWith('<!--', index)) {
                const found = source.indexOf('-->', index + 4);
                const end = found < 0 ? source.length : found + 3;
                const comment = source.slice(index, end);
                output += keepNotice(comment) ? comment : blank(comment);
                index = end;
                continue;
            }
            const tag = source.slice(index).toLowerCase().match(/^<(script|style)\b[^>]*>/);
            if (tag) {
                output += tag[0];
                index += tag[0].length;
                const closing = new RegExp('</' + tag[1] + '\\s*>', 'ig');
                closing.lastIndex = index;
                const found = closing.exec(source);
                const end = found ? found.index : source.length;
                output += scan(source.slice(index, end), {
                    quote: true,
                    backtick: tag[1] === 'script',
                    line: tag[1] === 'script',
                    block: true
                });
                if (found) {
                    output += found[0];
                    index = found.index + found[0].length;
                } else {
                    index = source.length;
                }
                continue;
            }
            output += source[index++];
        }
        return output;
    }

    if (extension === '.xml') {
        return source.replace(/<!--[\\s\\S]*?-->/g, comment => keepNotice(comment) ? comment : blank(comment));
    }

    let hash = false;
    if (extension === '.py') hash = 'python';
    else if (extension === '.ps1') hash = 'powershell';
    else if (extension === '.sh') hash = 'shell';
    else if (extension === '.bat' || extension === '.cmd') hash = 'batch';
    else if (extension === '.yml' || extension === '.yaml' || path.basename(file) === 'CMakeLists.txt' || path.basename(file) === 'Dockerfile' || path.basename(file) === 'Caddyfile.example') hash = 'config';

    const cStyle = ['.cpp', '.hpp', '.h', '.c', '.cc', '.cxx', '.cs', '.java', '.js', '.shader', '.s', '.asm', '.css'].includes(extension);
    const css = extension === '.css';
    let result = scan(source, {
        quote: true,
        backtick: extension === '.js',
        triple: extension === '.py' || extension === '.java',
        verbatim: extension === '.cs',
        rawCpp: ['.cpp', '.hpp', '.h', '.c', '.cc', '.cxx'].includes(extension),
        line: cStyle && !css,
        block: cStyle,
        hash,
        powershell: extension === '.ps1',
        powershellString: extension === '.ps1',
        backtickEscape: extension === '.ps1'
    });

    if (extension === '.bat' || extension === '.cmd') {
        result = result.split('\n').map(row => /^\\s*(?:REM(?:\\s|$)|::)/i.test(row) ? blank(row) : row).join('\n');
    }
    return result;
}

function walk(directory, result) {
    if (!fs.existsSync(directory)) return;
    for (const entry of fs.readdirSync(directory, { withFileTypes: true })) {
        if (entry.name === 'node_modules' || entry.name === 'build' || entry.name === 'dist' || entry.name === '.git') continue;
        const full = path.join(directory, entry.name);
        if (entry.isDirectory()) walk(full, result);
        else if (entry.isFile()) {
            const extension = path.extname(entry.name).toLowerCase();
            if (extensions.has(extension) || explicitNames.has(entry.name)) result.push(full);
        }
    }
}

const files = [];
for (const root of roots) walk(root, files);
for (const file of ['build.ps1', 'CMakeLists.txt', 'assets/Assets.S']) {
    if (fs.existsSync(file)) files.push(file);
}

let changed = 0;
for (const file of [...new Set(files)].sort()) {
    if (file === 'tools/strip_comments_once.js') continue;
    const original = fs.readFileSync(file, 'utf8');
    if (original.includes('\u0000')) continue;
    const cleaned = stripComments(original, file);
    if (cleaned !== original) {
        fs.writeFileSync(file, cleaned, 'utf8');
        changed++;
        process.stdout.write(file + '\n');
    }
}
process.stdout.write('Updated ' + changed + ' files from ' + files.length + ' first-party code files.\n');
