module sq.code;

import sq.app;
import sq.data;
import sq.gui;
import sq.nvim;
import std;

namespace sq::code
{

using data::JsonValue;

namespace
{

// Told to us on our own channel (its id given: `...`). A buffer's lines,
// as on_lines says them changed: from `first`, `old_last` lines then,
// `lines` now. The cursor: line and byte (0-based), the mode, and visual
// mode's other end.
//
// nvim's screen is the view's (`fit`), and one window has all of it: no
// splits. A command that opens a window (:help, :split, :copen, :pedit, an
// entry opened from a quickfix list) has its window alone, the others hidden
// with their buffers kept, as each buffer is a tab of the app's. :q with
// another buffer to show closes the buffer's tab and nvim stays, as :q in a
// split did. The page keys move as far as the view shows.
constexpr std::string_view lua = R"lua(
local chan = ...
vim.o.winminheight = 0
vim.o.winminwidth = 0
vim.o.helpheight = 0
vim.o.equalalways = false
vim.o.laststatus = 0
vim.o.showtabline = 0
vim.o.hidden = true
local group = vim.api.nvim_create_augroup('sq_code', { clear = true })
local function floating(win) return vim.api.nvim_win_get_config(win).relative ~= '' end
-- A window opened has the screen alone, once the command that opened it is
-- done: the others in its tab page hidden (their buffers kept), and it
-- current (:pedit opens one and stays where it was). Floating windows (a
-- popup, a hover) are no splits, and the command-line window is left be.
local function alone(win)
  if not vim.api.nvim_win_is_valid(win) or floating(win) or vim.fn.getcmdwintype() ~= '' then
    return
  end
  local tab = vim.api.nvim_win_get_tabpage(win)
  if tab ~= vim.api.nvim_get_current_tabpage() then return end
  if win ~= vim.api.nvim_get_current_win() then pcall(vim.api.nvim_set_current_win, win) end
  for _, other in ipairs(vim.api.nvim_tabpage_list_wins(tab)) do
    if other ~= win and vim.api.nvim_win_is_valid(other) and not floating(other) then
      pcall(vim.api.nvim_win_hide, other)
    end
  end
end
vim.api.nvim_create_autocmd('WinNew', { group = group, callback = function()
  local win = vim.api.nvim_get_current_win()
  vim.schedule(function() alone(win) end)
end })
local attached = {}
-- A buffer's name for the app: its file, else nvim://<its number> when it
-- has none (a quickfix or location list, :new, a terminal, a folder).
local function key_of(buf)
  local name = vim.api.nvim_buf_get_name(buf)
  local kind = vim.bo[buf].buftype
  if name == '' or (kind ~= '' and kind ~= 'help') or name:match('^%a[%w+.-]*://')
      or vim.fn.isdirectory(name) == 1 then
    return 'nvim://' .. buf
  end
  return name
end
local function title_of(buf)
  local info = vim.fn.getwininfo(vim.api.nvim_get_current_win())[1]
  if info and info.bufnr == buf and info.quickfix == 1 then
    return info.loclist == 1 and 'Location list' or 'Quickfix list'
  end
  if vim.bo[buf].buftype == 'terminal' then return 'Terminal' end
  local name = vim.api.nvim_buf_get_name(buf)
  if name == '' then return '[No Name]' end
  local tail = vim.fn.fnamemodify((name:gsub('/+$', '')), ':t')
  if tail == '' then tail = name end
  if vim.fn.isdirectory(name) == 1 then return tail .. '/' end
  return tail
end
-- Told once the command that showed it is done: a quickfix list, a
-- terminal and help are named and typed only after they are entered.
local function shown(buf)
  vim.schedule(function()
    if vim.api.nvim_buf_is_valid(buf) and vim.api.nvim_get_current_buf() == buf then
      vim.rpcnotify(chan, 'sq_buffer', key_of(buf), title_of(buf))
    end
  end)
end
package.loaded['sq_code'] = {
  -- A buffer with no file, followed: all its lines (there is no file to read).
  whole = function(buf)
    if vim.api.nvim_buf_is_valid(buf) then
      vim.rpcnotify(chan, 'sq_lines', 'nvim://' .. buf, 0, -1,
        vim.api.nvim_buf_get_lines(buf, 0, -1, false))
    end
  end,
}
local function cursor()
  local at = vim.api.nvim_win_get_cursor(0)
  local mode = vim.api.nvim_get_mode().mode
  local other = vim.fn.getpos('v')
  -- Last: whether the buffer is typed into (not help, a quickfix list, a
  -- 'nomodifiable' one), so a tap on it brings the keyboard up.
  local typed = (vim.bo.modifiable or vim.bo.buftype == 'terminal') and 1 or 0
  vim.rpcnotify(chan, 'sq_cursor', at[1] - 1, at[2], mode, other[2] - 1, math.max(other[3] - 1, 0),
    vim.fn.line('w0') - 1, typed)
end
local told = {} -- a buffer whose changes on_lines has told since it was followed
local function attach(buf)
  if attached[buf] then return end
  attached[buf] = true
  told[buf] = nil
  vim.api.nvim_buf_attach(buf, false, {
    on_lines = function(_, b, _, first, old_last, new_last)
      told[b] = true
      local lines = vim.api.nvim_buf_get_lines(b, first, new_last, false)
      vim.rpcnotify(chan, 'sq_lines', key_of(b), first, old_last - first, lines)
    end,
    on_detach = function(_, b) attached[b] = nil end,
  })
  -- Changed as it opened, which on_lines does not tell (a swap file's
  -- changes recovered, after BufEnter for :edit): once the open is done,
  -- and before any change it has told, all its lines, so the app shows what
  -- nvim has and would write. The app's text keeps an empty last line for
  -- a file that ends in a newline ('eol'), as nvim does not.
  vim.schedule(function()
    if vim.api.nvim_buf_is_valid(buf) and vim.bo[buf].modified and not told[buf] then
      local lines = vim.api.nvim_buf_get_lines(buf, 0, -1, false)
      if vim.bo[buf].eol then lines[#lines + 1] = '' end
      vim.rpcnotify(chan, 'sq_lines', key_of(buf), 0, -1, lines)
    end
  end)
end
vim.api.nvim_create_autocmd('BufEnter', { group = group, callback = function(a)
  attach(a.buf)
  shown(a.buf)
  cursor()
end })
vim.api.nvim_create_autocmd('BufFilePost', { group = group, callback = function(a)
  if not key_of(a.buf):match('^nvim://') then
    vim.rpcnotify(chan, 'sq_gone', 'nvim://' .. a.buf) -- :w name, :file name: a file now
  end
  shown(a.buf)
end })
vim.api.nvim_create_autocmd('BufWipeout', { group = group, callback = function(a)
  if key_of(a.buf):match('^nvim://') then vim.rpcnotify(chan, 'sq_gone', 'nvim://' .. a.buf) end
end })
-- :q in the one window, with another buffer to show: that one shown in a
-- window of its own first, so the :q closes this window and nvim stays; the
-- buffer's tab closes (it is in no window). A buffer with unsaved changes
-- is left to nvim (E37), and :q with tab pages or windows still about to
-- nvim too.
vim.api.nvim_create_autocmd('QuitPre', { group = group, callback = function()
  local win = vim.api.nvim_get_current_win()
  local buf = vim.api.nvim_win_get_buf(win)
  if floating(win) or vim.bo[buf].modified or #vim.api.nvim_list_tabpages() > 1 then return end
  for _, w in ipairs(vim.api.nvim_tabpage_list_wins(0)) do
    if w ~= win and not floating(w) then return end
  end
  local next = vim.fn.bufnr('#')
  if next < 1 or next == buf or not vim.api.nvim_buf_is_loaded(next) then
    next = -1
    for _, b in ipairs(vim.api.nvim_list_bufs()) do
      if b ~= buf and vim.api.nvim_buf_is_loaded(b) and vim.bo[b].buflisted then
        next = b
        break
      end
    end
  end
  if next < 1 then return end
  local key = key_of(buf)
  vim.cmd('noautocmd aboveleft split')
  vim.api.nvim_win_set_buf(0, next)
  vim.api.nvim_set_current_win(win)
  vim.schedule(function()
    if vim.api.nvim_buf_is_valid(buf) and vim.fn.bufwinid(buf) == -1 then
      vim.rpcnotify(chan, 'sq_gone', key)
    end
  end)
end })
vim.api.nvim_create_autocmd({ 'CursorMoved', 'CursorMovedI', 'ModeChanged', 'WinScrolled' },
  { group = group, callback = cursor })
vim.api.nvim_create_autocmd('User', { group = group, pattern = 'SqCodeCursor', callback = cursor })
vim.api.nvim_create_autocmd('BufWritePost', { group = group, callback = function(a)
  vim.rpcnotify(chan, 'sq_written', vim.api.nvim_buf_get_name(a.buf))
end })
-- Closed folds, as the view hides them: the buffer shown's, outermost
-- only, each its first line (0-based) and the lines after it, told when
-- they change. Looked for in full only after a z or ':' key, an edit with
-- folds that are not manual, another buffer or window, or a fold option
-- set; else only those told are checked (none: nothing to do).
local folds = { dirty = true, sent = {}, buf = -1, win = -1, tick = -1, pending = false }
local function closed_folds()
  local out = {}
  if not vim.wo.foldenable then return out end
  local last = vim.api.nvim_buf_line_count(0)
  local l = 1
  while l <= last do
    local start = vim.fn.foldclosed(l)
    if start ~= -1 then
      local stop = vim.fn.foldclosedend(l)
      out[#out + 1] = start - 1
      out[#out + 1] = stop - start
      l = stop + 1
    else
      l = l + 1
    end
  end
  return out
end
local function still_closed(sent)
  for i = 1, #sent, 2 do
    local start = sent[i] + 1
    if vim.fn.foldclosed(start) ~= start or vim.fn.foldclosedend(start) ~= start + sent[i + 1] then
      return false
    end
  end
  return true
end
local function check_folds()
  folds.pending = false
  local win = vim.api.nvim_get_current_win()
  if floating(win) then return end
  local buf = vim.api.nvim_get_current_buf()
  local tick = vim.b[buf].changedtick
  local same = buf == folds.buf and win == folds.win
  if same and not folds.dirty and vim.wo.foldenable == folds.enabled
      and (tick == folds.tick or vim.wo.foldmethod == 'manual') and still_closed(folds.sent) then
    folds.tick = tick
    return
  end
  local now = closed_folds()
  folds.dirty, folds.buf, folds.win, folds.tick = false, buf, win, tick
  folds.enabled = vim.wo.foldenable
  if not same or not vim.deep_equal(now, folds.sent) then
    folds.sent = now
    vim.rpcnotify(chan, 'sq_folds', key_of(buf), now)
  end
end
local function folds_later()
  if folds.pending then return end
  folds.pending = true
  vim.schedule(check_folds)
end
package.loaded['sq_code'].folds_now = function()
  folds.dirty = true
  folds_later()
end
vim.on_key(function(key)
  if key == 'z' or key == ':' then folds.dirty = true end
  folds_later()
end, vim.api.nvim_create_namespace('sq_code_folds'))
vim.api.nvim_create_autocmd({ 'BufEnter', 'WinEnter', 'CursorMoved' },
  { group = group, callback = folds_later })
vim.api.nvim_create_autocmd('OptionSet', { group = group,
  pattern = { 'foldenable', 'foldmethod', 'foldlevel', 'foldexpr', 'foldmarker', 'foldminlines' },
  callback = package.loaded['sq_code'].folds_now })
attach(vim.api.nvim_get_current_buf())
cursor()
folds_later()
)lua";

// The view's depth made nvim's folds (`...`: each run's line above, 0-based,
// and its length): manual folds of the line above and the run, closed, in
// place of the window's others. None: the folds removed.
constexpr std::string_view depth_lua = R"lua(
local runs = ...
vim.wo.foldmethod = 'manual'
pcall(vim.cmd, 'normal! zE')
local last = vim.api.nvim_buf_line_count(0)
for i = 1, #runs, 2 do
  local first = runs[i] + 1
  local stop = math.min(first + runs[i + 1], last)
  if stop > first then pcall(vim.cmd, first .. ',' .. stop .. 'fold') end
end
vim.wo.foldenable = true
vim.wo.foldlevel = 0
require('sq_code').folds_now()
)lua";

// A tap on a fold's marker: the fold after line `...` (0-based) opened.
constexpr std::string_view open_fold_lua = R"lua(
local head = ...
pcall(vim.cmd, (head + 1) .. 'foldopen')
require('sq_code').folds_now()
)lua";

// The app's commands (`...`: our channel, then each as {name, takes
// arguments, what the first completes from}), each telling us its name and
// arguments when run. Arguments after the first complete as file names.
constexpr std::string_view commands_lua = R"lua(
local chan, commands = ...
for _, c in ipairs(commands) do
  local name, takes, first = c[1], c[2], c[3]
  local opts = { force = true, nargs = takes and '*' or 0 }
  if takes then
    opts.complete = function(lead, line)
      local words = #vim.split(vim.trim(line), '%s+')
      if words - (lead == '' and 0 or 1) <= 1 then
        local low = lead:lower()
        return vim.tbl_filter(function(f) return f:lower():sub(1, #low) == low end, first)
      end
      return vim.fn.getcompletion(lead, 'file')
    end
  end
  vim.api.nvim_create_user_command(name, function(o)
    vim.rpcnotify(chan, 'sq_command', name, o.args or '')
  end, opts)
end
)lua";

// Buffers closed (`...`: their paths, then whether to write their edits
// first): the paths of those that could not be written, which stay. A
// buffer with no file (nvim://<number>) has nothing to write: it is wiped.
constexpr std::string_view close_lua = R"lua(
local paths, save = ...
local wanted = {}
for _, path in ipairs(paths) do wanted[path] = true end
local stayed = {}
for _, buf in ipairs(vim.api.nvim_list_bufs()) do
  local name = vim.api.nvim_buf_get_name(buf)
  local no_file = wanted['nvim://' .. buf]
  if wanted[name] or no_file then
    local ok, err = true, nil
    if save and not no_file and vim.api.nvim_buf_is_loaded(buf) and vim.bo[buf].modified then
      ok, err = pcall(vim.api.nvim_buf_call, buf, function() vim.cmd('update') end)
    end
    if ok then
      -- The tab closed was nvim's buffer: the one before shown (its tab), or
      -- another open one; an empty buffer only when none is left.
      if buf == vim.api.nvim_get_current_buf() then
        local next = vim.fn.bufnr('#')
        local function open(b)
          return b > 0 and b ~= buf and vim.api.nvim_buf_is_loaded(b) and vim.bo[b].buflisted
            and not wanted[vim.api.nvim_buf_get_name(b)] and not wanted['nvim://' .. b]
        end
        if not open(next) then
          next = -1
          for _, b in ipairs(vim.api.nvim_list_bufs()) do
            if open(b) then next = b break end
          end
        end
        if next > 0 then vim.api.nvim_set_current_buf(next) else vim.cmd('enew!') end
      end
      pcall(vim.api.nvim_buf_delete, buf, { force = true })
    else
      local why = tostring(err)
      why = why:match('E%d+: [^\n]*') or why:match('[^\n]*')
      local said = 'Not saved: ' .. vim.fn.fnamemodify(name, ':t') .. ': ' .. why
      vim.schedule(function() vim.api.nvim_echo({ { said, 'ErrorMsg' } }, true, {}) end)
      stayed[#stayed + 1] = name
    end
  end
end
return stayed
)lua";

// A file moved on the disk (`...`: from, to): its buffer, or each under it,
// read again as the new file, its edits put back. A buffer only renamed
// (nvim_buf_set_name) would not write: E13, the file is another.
constexpr std::string_view rename_lua = R"lua(
local from, to = ...
for _, buf in ipairs(vim.api.nvim_list_bufs()) do
  local name = vim.api.nvim_buf_get_name(buf)
  local rest = nil
  if name == from then rest = ''
  elseif name:sub(1, #from + 1) == from .. '/' then rest = name:sub(#from + 1) end
  if rest ~= nil and vim.api.nvim_buf_is_loaded(buf) then
    local moved = vim.fn.bufadd(to .. rest)
    vim.fn.bufload(moved)
    vim.bo[moved].buflisted = true
    if vim.bo[buf].modified then
      vim.api.nvim_buf_set_lines(moved, 0, -1, false, vim.api.nvim_buf_get_lines(buf, 0, -1, false))
    end
    for _, win in ipairs(vim.fn.win_findbuf(buf)) do vim.api.nvim_win_set_buf(win, moved) end
    pcall(vim.api.nvim_buf_delete, buf, { force = true })
  end
end
)lua";

// A buffer shown (`...`: its file, or nvim://<number>), as the app's tab
// was: any error told after this notification has gone.
constexpr std::string_view show_lua = R"lua(
local path = ...
local buf = path:match('^nvim://(%d+)$')
local ok, err
if buf then
  ok, err = pcall(vim.api.nvim_set_current_buf, tonumber(buf))
else
  -- :silent: a swap file's recovery is told by the app, not in nvim's lines
  ok, err = pcall(vim.cmd.edit, { args = { vim.fn.fnameescape(path) }, mods = { silent = true } })
end
if not ok then
  local said = tostring(err):match('E%d+: [^\n]*') or tostring(err)
  vim.schedule(function() vim.api.nvim_echo({ { said, 'ErrorMsg' } }, true, {}) end)
end
)lua";

// The view scrolled by touch (`...`: its top line, 0-based): nvim's window
// scrolled the same way, its cursor brought inside it (as a mouse wheel
// does), so the page keys go on from what is shown.
constexpr std::string_view scroll_lua = R"lua(
local top = ...
local last = vim.api.nvim_buf_line_count(0)
top = math.min(math.max(top + 1, 1), last)
local height = vim.api.nvim_win_get_height(0)
local off = math.min(vim.fn.eval('&scrolloff'), math.floor((height - 1) / 2))
local line = vim.api.nvim_win_get_cursor(0)[1]
local low = top == 1 and 1 or top + off
local high = math.min(top + height - 1 - off, last)
line = math.min(math.max(line, low), math.max(high, low))
vim.fn.winrestview({ topline = top, lnum = line })
)lua";

// A tap (`...`: line and byte column, 0-based): nvim's cursor put there.
// In a quickfix or location list, a tap opens the entry, as Enter does.
// In help, a tap on a link follows it, as Ctrl-] does there: a |tag| or an
// 'option' that nvim has. The cursor goes onto the link first, since Ctrl-]
// takes the keyword under it, and help's keywords are whole tags. A tag
// that isn't found is told after this notification has gone (an error
// written during one would hold nvim at a press-Enter prompt).
/// A touch selection as visual mode: from (line, byte) to (line, byte),
/// the end not in it, 0-based. The marks '< and '> on its first and last
/// characters, and gv typed after this returns, so nvim selects them as v
/// would (Esc after v makes the last visual mode charwise). Out of insert
/// mode by stopinsert, out of another (visual) by <C-\><C-n> typed before
/// gv. An empty one: normal mode, the cursor there.
constexpr std::string_view select_lua = R"lua(
local fl, fc, tl, tc = ...
local mode = vim.api.nvim_get_mode().mode:sub(1, 1)
local esc = ''
if mode == 'i' or mode == 'R' then vim.cmd('stopinsert')
elseif mode ~= 'n' then esc = vim.api.nvim_replace_termcodes('<C-\\><C-n>', true, false, true) end
local last = vim.api.nvim_buf_line_count(0)
fl, tl = math.min(fl + 1, last), math.min(tl + 1, last)
local function line_of(n) return vim.api.nvim_buf_get_lines(0, n - 1, n, false)[1] or '' end
fc = math.min(fc, #line_of(fl))
if fl == tl and fc >= tc then
  if esc ~= '' then vim.api.nvim_feedkeys(esc, 'n', false) end
  vim.schedule(function() vim.api.nvim_win_set_cursor(0, { fl, fc }) end)
  return
end
-- The last character selected: the one before the end (the line before's
-- last, the end at a line's start).
if tc == 0 and tl > fl then
  tl = tl - 1
  tc = #line_of(tl)
end
local text = line_of(tl)
tc = math.min(tc, #text)
local lc = tc
if tc > 0 then lc = tc + vim.str_utf_start(text, tc) end
vim.api.nvim_win_set_cursor(0, { fl, fc })
vim.cmd('normal! \27v\27')
vim.fn.setpos("'<", { 0, fl, fc + 1, 0 })
vim.fn.setpos("'>", { 0, tl, math.max(lc, 1), 0 })
vim.api.nvim_feedkeys(esc .. 'gv', 'n', false)
)lua";

constexpr std::string_view tap_lua = R"lua(
local line, col = ...
local last = vim.api.nvim_buf_line_count(0)
line = math.min(line + 1, last)
vim.api.nvim_win_set_cursor(0, { line, col })
local function said(err)
  local text = tostring(err):match('E%d+: [^\n]*') or tostring(err)
  vim.schedule(function() vim.api.nvim_echo({ { text, 'ErrorMsg' } }, true, {}) end)
end
if vim.bo.buftype == 'quickfix' then
  -- A quickfix or location list: the entry tapped opened, as Enter does.
  local loc = vim.fn.getwininfo(vim.api.nvim_get_current_win())[1].loclist == 1
  local ok, err = pcall(vim.cmd, line .. (loc and 'll' or 'cc'))
  if not ok then said(err) end
  return
end
if vim.bo.buftype ~= 'help' then return end
local text = vim.api.nvim_buf_get_lines(0, line - 1, line, false)[1] or ''
local at = col + 1
local start = nil
for s, _, e in text:gmatch('()|([^|%s]+)|()') do
  if at >= s and at < e then start = s break end
end
if start == nil then
  for s, name, e in text:gmatch("()'(%l%l+)'()") do
    if at >= s and at < e and vim.fn.exists('+' .. name) == 1 then start = s break end
  end
end
if start == nil then return end
vim.api.nvim_win_set_cursor(0, { line, start })
local ok, err = pcall(vim.cmd, 'exe "normal! \\<C-]>"')
if not ok then said(err) end
)lua";

[[nodiscard]] std::int64_t integer_of( const JsonValue &value ) noexcept
{
    if( const std::int64_t *n = value.signed_integer_if() ) {
        return *n;
    }
    if( const std::uint64_t *n = value.unsigned_integer_if() ) {
        return static_cast<std::int64_t>( *n );
    }
    return 0;
}

[[nodiscard]] std::string string_of( const JsonValue &value )
{
    const std::string *text = value.string_if();
    return text != nullptr ? *text : std::string();
}

/// Past the character at byte `column` of `line` (one past it, past the line's end).
[[nodiscard]] std::size_t past_char( std::string_view line, std::size_t column ) noexcept
{
    if( column >= line.size() ) {
        return column + 1;
    }
    ++column;
    while( column < line.size() &&
           ( static_cast<unsigned char>( line[column] ) & 0xC0U ) == 0x80U ) {
        ++column;
    }
    return column;
}

[[nodiscard]] gui::TextPosition position( std::int64_t line, std::int64_t column ) noexcept
{
    return { static_cast<std::size_t>( std::max<std::int64_t>( 0, line ) ),
             static_cast<std::size_t>( std::max<std::int64_t>( 0, column ) ) };
}

[[nodiscard]] std::string absolute( const std::string &directory, const std::string &path )
{
    if( path.empty() || path.front() == '/' ) {
        return path;
    }
    return directory + "/" + path;
}

} // namespace

std::string_view NvimMode::telling() noexcept
{
    return lua;
}

NvimMode::~NvimMode()
{
    nvim_.stop();
}

term::PtyResult NvimMode::start( const Options &options, EditText &text )
{
    nvim::NvimClient::Options o;
    o.program = options.program;
    o.arguments = options.arguments;
    // Opened as show() opens the rest: with :silent, so a swap file's
    // recovery is told by the app, not as nvim's lines in its output.
    std::string quoted;
    for( const char c : options.path ) {
        quoted += c;
        if( c == '\'' ) {
            quoted += c;
        }
    }
    o.arguments.emplace_back( "-c" );
    o.arguments.push_back( "exe 'silent edit' fnameescape('" + quoted + "')" );
    o.environment = options.environment;
    o.directory = options.directory;
    if( term::PtyResult started = nvim_.start( o ); !started.has_value() ) {
        return started;
    }
    text_ = &text;
    path_ = absolute( options.directory, options.path );
    // Its cells are not drawn, so none are kept: the command line, messages
    // and the completion menu come as events of their own. The view's size
    // once it has one (`fit`).
    nvim_.grid().keep_cells( false );
    columns_ = 80;
    rows_ = 24;
    top_.reset();
    // A new nvim: no folds yet, and the view's depth made its folds anew.
    folds_key_.clear();
    folds_.clear();
    ++folds_version_;
    depth_sent_ = CodeView::all_depths;
    depth_path_.clear();
    static_cast<void>( nvim_.attach(
        columns_, rows_,
        { .tabline = false, .popupmenu = true, .cmdline = true, .messages = true } ) );
    // Our channel's id first: the Lua tells it.
    channel_asked_ = nvim_.request( "nvim_get_api_info", {} );
    attached_ = false;
    return {};
}

void NvimMode::follow( std::string path, EditText &text )
{
    path_ = std::move( path );
    text_ = &text;
    top_.reset(); // another buffer: its top told anew
    if( !attached_ ) {
        return;
    }
    if( const std::optional<std::int64_t> buffer = buffer_number( path_ ) ) {
        // No file for the app to read: nvim sends all its lines.
        nvim_.notify( "nvim_exec_lua", { JsonValue( "require('sq_code').whole(...)" ),
                                         JsonValue( JsonValue::Array{ JsonValue( *buffer ) } ) } );
    }
    nvim_.notify( "nvim_exec_autocmds",
                  { JsonValue( "User" ), JsonValue( JsonValue::Object{
                                             { "pattern", JsonValue( "SqCodeCursor" ) } } ) } );
}

void NvimMode::show( std::string_view path )
{
    nvim_.notify( "nvim_exec_lua",
                  { JsonValue( show_lua ), JsonValue( JsonValue::Array{ JsonValue( path ) } ) } );
}

std::optional<std::int64_t> NvimMode::buffer_number( std::string_view path ) noexcept
{
    constexpr std::string_view scheme = "nvim://";
    if( !path.starts_with( scheme ) || path.size() == scheme.size() ) {
        return std::nullopt;
    }
    std::int64_t number = 0;
    const char *first = path.data() + scheme.size();
    const char *last = path.data() + path.size();
    const auto [end, error] = std::from_chars( first, last, number );
    if( error != std::errc{} || end != last || number <= 0 ) {
        return std::nullopt;
    }
    return number;
}

void NvimMode::take_output()
{
    const nvim::NvimGrid &grid = nvim_.grid();
    if( grid.messages_version() == messages_seen_ ) {
        return;
    }
    messages_seen_ = grid.messages_version();
    const std::span<const nvim::NvimMessage> shown = grid.messages();
    const bool prompt = !shown.empty() && shown.back().kind == "return_prompt";
    std::string printed;
    for( const nvim::NvimMessage &m : shown ) {
        if( m.kind == "return_prompt" ) {
            continue;
        }
        if( !printed.empty() && printed.back() != '\n' ) {
            printed += '\n';
        }
        printed += m.text;
    }
    const std::size_t first = printed.find_first_not_of( "\r\n" );
    const std::size_t last = printed.find_last_not_of( "\r\n" );
    printed =
        first == std::string::npos ? std::string() : printed.substr( first, last - first + 1 );
    if( !printed.empty() && ( prompt || printed.find( '\n' ) != std::string::npos ) ) {
        if( printed != output_ ) {
            output_ = std::move( printed );
            ++output_version_;
        }
    }
    if( prompt ) {
        nvim_.input( "<Esc>" );
    }
}

void NvimMode::fit( CodeView &view )
{
    const std::size_t rows = view.rows_shown();
    const std::size_t columns = view.columns_shown();
    if( rows == 0 || columns == 0 ) {
        return; // not laid out yet
    }
    // Two rows at least, so a second window has a status line and a row.
    const auto r = static_cast<std::uint16_t>( std::clamp<std::size_t>( rows, 2, 1000 ) );
    const auto c = static_cast<std::uint16_t>( std::clamp<std::size_t>( columns, 10, 1000 ) );
    if( r != rows_ || c != columns_ ) {
        rows_ = r;
        columns_ = c;
        nvim_.resize( c, r );
    }
    // Scrolled by touch and let go: nvim's window scrolled to match.
    if( attached_ && top_ && !view.held() && !view.flinging() && view.top_line() != *top_ ) {
        top_ = view.top_line();
        nvim_.notify(
            "nvim_exec_lua",
            { JsonValue( scroll_lua ),
              JsonValue( JsonValue::Array{ JsonValue( static_cast<std::int64_t>( *top_ ) ) } ) } );
    }
}

EditText *NvimMode::text_of( std::string_view name ) const noexcept
{
    if( name == path_ ) {
        return text_;
    }
    return text_for_ != nullptr && !name.empty() ? text_for_( text_for_context_, name ) : nullptr;
}

void NvimMode::command( std::string_view command )
{
    nvim_.notify( "nvim_command", { JsonValue( command ) } );
}

namespace
{

// Save: `:update`, or for a buffer with no file the path asked on the
// command line (input(), as vim.ui.input is) and `:saveas` there. A
// special buffer (help, a list, a terminal) is never asked about.
constexpr std::string_view save_lua = R"lua(
local function said(err)
  local text = tostring(err):match('E%d+: [^\n]*') or tostring(err)
  vim.schedule(function() vim.api.nvim_echo({ { text, 'ErrorMsg' } }, true, {}) end)
end
if vim.bo.buftype ~= '' then return end
if vim.api.nvim_buf_get_name(0) ~= '' then
  local ok, err = pcall(vim.cmd, 'silent update') -- the tab shows it saved
  if not ok then said(err) end
  return
end
vim.ui.input({ prompt = 'Save as: ', default = vim.fn.getcwd() .. '/', completion = 'file' }, function(path)
  if path == nil or path == '' or path:sub(-1) == '/' then return end
  local ok, err = pcall(vim.cmd, 'saveas ' .. vim.fn.fnameescape(path))
  if not ok then said(err) end
end)
)lua";

} // namespace

void NvimMode::save()
{
    nvim_.notify( "nvim_exec_lua",
                  { JsonValue( std::string( save_lua ) ), JsonValue( JsonValue::Array{} ) } );
}

std::uint32_t NvimMode::evaluate( std::string_view code )
{
    return evaluate( code, {} );
}

std::uint32_t NvimMode::evaluate( std::string_view code, JsonValue::Array arguments )
{
    const std::uint32_t id = nvim_.request(
        "nvim_exec_lua", { JsonValue( code ), JsonValue( std::move( arguments ) ) } );
    evaluating_.push_back( id );
    return id;
}

std::uint32_t NvimMode::close_buffers( const std::vector<std::string> &paths, bool save )
{
    JsonValue::Array names;
    names.reserve( paths.size() );
    for( const std::string &path : paths ) {
        names.emplace_back( path );
    }
    JsonValue::Array arguments{ JsonValue( std::move( names ) ), JsonValue( save ) };
    if( !save ) {
        // Every buffer goes: nothing to answer, so nothing is kept for one.
        nvim_.notify( "nvim_exec_lua",
                      { JsonValue( close_lua ), JsonValue( std::move( arguments ) ) } );
        return 0;
    }
    return evaluate( close_lua, std::move( arguments ) );
}

void NvimMode::rename_buffers( std::string_view from, std::string_view to )
{
    nvim_.notify( "nvim_exec_lua",
                  { JsonValue( rename_lua ),
                    JsonValue( JsonValue::Array{ JsonValue( from ), JsonValue( to ) } ) } );
}

std::uint32_t NvimMode::complete( std::string_view line )
{
    return evaluate( "return vim.fn.getcompletion(..., 'cmdline')", { JsonValue( line ) } );
}

void NvimMode::run( std::string_view line )
{
    nvim_.input( "<C-\\><C-n>:" + nvim::text_keys( line ) + "<CR>" );
}

void NvimMode::define_commands( std::vector<NvimCommand> commands )
{
    commands_ = std::move( commands );
    send_commands();
}

void NvimMode::send_commands()
{
    if( !attached_ || commands_.empty() ) {
        return;
    }
    JsonValue::Array names;
    names.reserve( commands_.size() );
    for( const NvimCommand &c : commands_ ) {
        JsonValue::Array first;
        first.reserve( c.first.size() );
        for( const std::string &f : c.first ) {
            first.emplace_back( f );
        }
        names.emplace_back( JsonValue::Array{ JsonValue( c.name ), JsonValue( c.takes_args ),
                                              JsonValue( std::move( first ) ) } );
    }
    static_cast<void>( nvim_.request(
        "nvim_exec_lua",
        { JsonValue( commands_lua ),
          JsonValue( JsonValue::Array{ channel_, JsonValue( std::move( names ) ) } ) } ) );
}

std::string completed_line( std::string_view line, std::string_view match )
{
    const auto lower = []( char c ) noexcept {
        return static_cast<char>( std::tolower( static_cast<unsigned char>( c ) ) );
    };
    // The longest end of `line` that `match` begins with.
    for( std::size_t from = 0; from < line.size(); ++from ) {
        const std::string_view end = line.substr( from );
        if( end.size() <= match.size() &&
            std::ranges::equal( end, match.substr( 0, end.size() ), {}, lower, lower ) ) {
            return std::string( line.substr( 0, from ) ) + std::string( match );
        }
    }
    const std::size_t cut = line.find_last_of( " \t=&:,|!" );
    const std::size_t from = cut == std::string_view::npos ? 0 : cut + 1;
    return std::string( line.substr( 0, from ) ) + std::string( match );
}

std::optional<JsonValue> NvimMode::answer( std::uint32_t id )
{
    const auto found =
        std::ranges::find_if( answers_, [id]( const auto &a ) { return a.first == id; } );
    if( found == answers_.end() ) {
        return std::nullopt;
    }
    JsonValue value = std::move( found->second );
    answers_.erase( found );
    return value;
}

void NvimMode::poll( CodeView &view )
{
    const auto line_of = [&]( gui::TextPosition at ) {
        return text_ != nullptr ? text_->line( at.line ) : std::string_view();
    };
    for( const data::RpcMessage &m : nvim_.poll() ) {
        if( m.kind == data::RpcMessage::Kind::response && !attached_ && m.id == channel_asked_ ) {
            const JsonValue::Array *info = m.result.array_if();
            if( info != nullptr && !info->empty() ) {
                channel_ = ( *info )[0];
                static_cast<void>( nvim_.request(
                    "nvim_exec_lua",
                    { JsonValue( lua ), JsonValue( JsonValue::Array{ channel_ } ) } ) );
                attached_ = true;
                send_commands();
            }
            continue;
        }
        if( m.kind == data::RpcMessage::Kind::response ) {
            // Kept only when `evaluate` asked: other answers are not wanted.
            if( const auto asked = std::ranges::find( evaluating_, m.id );
                asked != evaluating_.end() ) {
                evaluating_.erase( asked );
                answers_.emplace_back( m.id, m.error.is_null() ? m.result : JsonValue( nullptr ) );
            }
            continue;
        }
        if( m.kind == data::RpcMessage::Kind::request ) {
            // Nothing is asked of us that needs an answer: none, so it does not wait.
            nvim_.respond( m.id, JsonValue( nullptr ), JsonValue( nullptr ) );
            continue;
        }
        if( m.kind != data::RpcMessage::Kind::notification ) {
            continue;
        }
        const JsonValue::Array *args = m.params.array_if();
        if( args == nullptr ) {
            continue;
        }
        if( m.method == "sq_lines" && args->size() >= 4 ) {
            EditText *lines_text = text_of( string_of( ( *args )[0] ) );
            if( lines_text == nullptr ) {
                continue; // a buffer whose file is not open
            }
            std::vector<std::string> lines;
            if( const JsonValue::Array *new_lines = ( *args )[3].array_if() ) {
                for( const JsonValue &l : *new_lines ) {
                    lines.push_back( string_of( l ) );
                }
            }
            const std::int64_t old = integer_of( ( *args )[2] );
            // -1: all its lines (a buffer with no file, followed).
            lines_text->replace_lines(
                static_cast<std::size_t>( std::max<std::int64_t>( 0, integer_of( ( *args )[1] ) ) ),
                old < 0 ? lines_text->line_count() : static_cast<std::size_t>( old ),
                std::move( lines ) );
            if( no_file( string_of( ( *args )[0] ) ) ) {
                lines_text->mark_saved(); // nothing to save it to
            }
        } else if( m.method == "sq_cursor" && args->size() >= 5 ) {
            const std::string mode = string_of( ( *args )[2] );
            // Visual modes (v, V, ^V): a selection from the other end; V the
            // whole lines.
            std::optional<gui::TextPosition> anchor;
            gui::TextPosition at =
                position( integer_of( ( *args )[0] ), integer_of( ( *args )[1] ) );
            if( !mode.empty() && ( mode[0] == 'v' || mode[0] == 'V' || mode[0] == '\x16' ) ) {
                gui::TextPosition other =
                    position( integer_of( ( *args )[3] ), integer_of( ( *args )[4] ) );
                if( mode[0] == 'V' ) {
                    const bool down = other <= at;
                    other.column = down ? 0 : std::numeric_limits<std::size_t>::max();
                    at.column = down ? std::numeric_limits<std::size_t>::max() : 0;
                } else if( other <= at ) {
                    // The character under the cursor is selected too: all its bytes.
                    at.column = past_char( line_of( at ), at.column );
                } else {
                    other.column = past_char( line_of( other ), other.column );
                }
                anchor = other;
            }
            // nvim's window scrolled (Ctrl-D, zt, a jump): the view the same.
            if( args->size() >= 6 ) {
                const auto top = static_cast<std::size_t>(
                    std::max<std::int64_t>( 0, integer_of( ( *args )[5] ) ) );
                if( top != top_ ) {
                    top_ = top;
                    view.show_top_line( top );
                }
            }
            if( args->size() >= 7 ) {
                typed_ = integer_of( ( *args )[6] ) != 0;
            }
            view.show_cursor( at, anchor );
            view.set_caret_shape( mode.starts_with( 'i' )   ? CaretShape::bar
                                  : mode.starts_with( 'R' ) ? CaretShape::underline
                                                            : CaretShape::block );
        } else if( m.method == "sq_written" && !args->empty() ) {
            std::string name = string_of( ( *args )[0] );
            if( EditText *written = text_of( name ) ) {
                written->mark_saved();
            }
            written_.push_back( std::move( name ) );
        } else if( m.method == "sq_command" && !args->empty() ) {
            commanded_.push_back(
                { .name = string_of( ( *args )[0] ),
                  .args = args->size() >= 2 ? string_of( ( *args )[1] ) : std::string() } );
        } else if( m.method == "sq_buffer" && !args->empty() ) {
            std::string name = string_of( ( *args )[0] );
            if( !name.empty() && name != path_ ) {
                switched_ =
                    Shown{ .path = std::move( name ),
                           .title = args->size() >= 2 ? string_of( ( *args )[1] ) : std::string() };
            }
        } else if( m.method == "sq_gone" && !args->empty() ) {
            gone_.push_back( string_of( ( *args )[0] ) );
        } else if( m.method == "sq_folds" && args->size() >= 2 ) {
            folds_key_ = string_of( ( *args )[0] );
            folds_.clear();
            if( const JsonValue::Array *flat = ( *args )[1].array_if() ) {
                for( std::size_t i = 0; i + 1 < flat->size(); i += 2 ) {
                    const auto head = std::clamp<std::int64_t>(
                        integer_of( ( *flat )[i] ), 0, std::numeric_limits<std::uint32_t>::max() );
                    const auto lines =
                        std::clamp<std::int64_t>( integer_of( ( *flat )[i + 1] ), 0,
                                                  std::numeric_limits<std::uint32_t>::max() );
                    folds_.push_back( { .head = static_cast<std::uint32_t>( head ),
                                        .lines = static_cast<std::uint32_t>( lines ) } );
                }
            }
            ++folds_version_;
        }
    }
    take_output();
    fit( view );
    sync_folds( view );
}

void NvimMode::sync_folds( CodeView &view )
{
    if( !attached_ ) {
        return;
    }
    // The view hides nvim's folds of the buffer it shows, none until told.
    if( !view.folds_told() || folds_told_path_ != path_ || folds_told_version_ != folds_version_ ) {
        view.tell_folds( folds_key_ == path_ ? folds_ : std::vector<CodeView::Fold>{} );
        folds_told_path_ = path_;
        folds_told_version_ = folds_version_;
    }
    // Its depth nvim's folds: when it changes, or another buffer is shown at one.
    const std::size_t depth = view.depth();
    if( depth == depth_sent_ && ( depth == CodeView::all_depths || depth_path_ == path_ ) ) {
        return;
    }
    depth_sent_ = depth;
    depth_path_ = path_;
    JsonValue::Array runs;
    for( const CodeView::Fold &run : view.depth_folds() ) {
        runs.emplace_back( static_cast<std::int64_t>( run.head ) );
        runs.emplace_back( static_cast<std::int64_t>( run.lines ) );
    }
    nvim_.notify( "nvim_exec_lua",
                  { JsonValue( std::string( depth_lua ) ),
                    JsonValue( JsonValue::Array{ JsonValue( std::move( runs ) ) } ) } );
}

bool NvimMode::fold_opened( std::size_t head )
{
    nvim_.notify(
        "nvim_exec_lua",
        { JsonValue( std::string( open_fold_lua ) ),
          JsonValue( JsonValue::Array{ JsonValue( static_cast<std::int64_t>( head ) ) } ) } );
    return true;
}

bool NvimMode::key( app::Key key, app::KeyModifiers modifiers )
{
    // A space without Ctrl, Alt or Meta is also sent as its text (a phone's
    // keyboard, Android's key events, SDL): typed once, from the text. Taken
    // as a key too it typed two spaces, or three with Clever Keys.
    if( key == app::Key::space && !modifiers.control && !modifiers.alt && !modifiers.meta ) {
        return false;
    }
    const std::string keys = nvim::key_keys( key, modifiers );
    if( keys.empty() ) {
        return false;
    }
    nvim_.input( keys );
    return true;
}

bool NvimMode::text( std::string_view text, app::KeyModifiers modifiers )
{
    if( text == "\n" || text == "\r" ) {
        nvim_.input( "<CR>" );
        return true;
    }
    nvim_.input( nvim::text_keys( text, modifiers ) );
    return true;
}

bool NvimMode::cut()
{
    // The selection shown is visual mode's; leaving it keeps its marks, so gv
    // takes the same text back whatever mode nvim was in.
    nvim_.input( "<C-\\><C-n>gvd" );
    return true;
}

void NvimMode::selected( gui::TextPosition from, gui::TextPosition to )
{
    nvim_.notify(
        "nvim_exec_lua",
        { JsonValue( std::string( select_lua ) ),
          JsonValue( JsonValue::Array{ JsonValue( static_cast<std::int64_t>( from.line ) ),
                                       JsonValue( static_cast<std::int64_t>( from.column ) ),
                                       JsonValue( static_cast<std::int64_t>( to.line ) ),
                                       JsonValue( static_cast<std::int64_t>( to.column ) ) } ) } );
}

void NvimMode::tapped( gui::TextPosition at )
{
    nvim_.notify(
        "nvim_exec_lua",
        { JsonValue( std::string( tap_lua ) ),
          JsonValue( JsonValue::Array{ JsonValue( static_cast<std::int64_t>( at.line ) ),
                                       JsonValue( static_cast<std::int64_t>( at.column ) ) } ) } );
}

} // namespace sq::code
