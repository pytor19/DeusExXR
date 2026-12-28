import java.io.ByteArrayOutputStream;
import java.io.DataOutputStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.security.MessageDigest;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.zip.Deflater;
import java.util.zip.DeflaterOutputStream;

/**
 * Makes the patch that turns a player's own DeusEx.u into the one DXController needs:
 *
 *     java MakePatch.java <original DeusEx.u> <edited DeusEx.u> <output>
 *
 * The app applies it with ScriptPatcher.java. The file is big-endian: "DXP1", the original's size (4) and
 * SHA-256 (32), the result's size (4) and SHA-256 (32), then deflated steps. A step is an original position (4),
 * a length (4), a count of new bytes (4), then <length> bytes to add to the original's and the new bytes.
 * A position of -1 ends it.
 */
final class MakePatch {
    private static final int GRAM = 8;
    // Shorter matches make a longer patch, longer ones carry more of the original along.
    private static final int ANCHOR = 12;
    private static final int BITS = 23;
    private static final int PROBES = 48;

    private record Step(int source, int target, int length) {}

    public static void main(String[] args) throws Exception {
        byte[] original = Files.readAllBytes(Path.of(args[0]));
        byte[] edited = Files.readAllBytes(Path.of(args[1]));
        List<Step> steps = grow(anchors(original, edited), original, edited);

        ByteArrayOutputStream file = new ByteArrayOutputStream();
        DataOutputStream head = new DataOutputStream(file);
        head.writeBytes("DXP1");
        head.writeInt(original.length);
        head.write(MessageDigest.getInstance("SHA-256").digest(original));
        head.writeInt(edited.length);
        head.write(MessageDigest.getInstance("SHA-256").digest(edited));
        long fresh = 0;
        long changed = 0;
        try (DataOutputStream out = new DataOutputStream(new DeflaterOutputStream(file, new Deflater(9)))) {
            int first = steps.isEmpty() ? edited.length : steps.get(0).target;
            fresh += write(out, original, edited, new Step(0, 0, 0), first);
            for (int i = 0; i < steps.size(); i++) {
                Step step = steps.get(i);
                int next = i + 1 < steps.size() ? steps.get(i + 1).target : edited.length;
                fresh += write(out, original, edited, step, next);
                for (int k = 0; k < step.length; k++) {
                    changed += original[step.source + k] != edited[step.target + k] ? 1 : 0;
                }
            }
            out.writeInt(-1);
        }
        Files.write(Path.of(args[2]), file.toByteArray());
        System.out.printf("%d steps, %d new and %d changed bytes of %d, patch %d bytes%n",
            steps.size(), fresh, changed, edited.length, file.size());
    }

    private static int write(DataOutputStream out, byte[] original, byte[] edited, Step step, int next) throws Exception {
        int end = step.target + step.length;
        out.writeInt(step.source);
        out.writeInt(step.length);
        out.writeInt(next - end);
        byte[] difference = new byte[step.length];
        for (int k = 0; k < step.length; k++) {
            difference[k] = (byte) (edited[step.target + k] - original[step.source + k]);
        }
        out.write(difference);
        out.write(edited, end, next - end);
        return next - end;
    }

    private static int hash(byte[] data, int at) {
        long word = 0;
        for (int k = 0; k < GRAM; k++) {
            word = (word << 8) | (data[at + k] & 0xff);
        }
        return (int) ((word * 0x9E3779B97F4A7C15L) >>> (64 - BITS));
    }

    private static int same(byte[] a, int i, byte[] b, int j) {
        int length = Arrays.mismatch(a, i, a.length, b, j, b.length);
        return length < 0 ? a.length - i : length;
    }

    /** Exact matches from the start of the edited file to its end. */
    private static List<Step> anchors(byte[] original, byte[] edited) {
        int[] heads = new int[1 << BITS];
        int[] older = new int[original.length];
        Arrays.fill(heads, -1);
        for (int i = original.length - GRAM; i >= 0; i--) {
            int slot = hash(original, i);
            older[i] = heads[slot];
            heads[slot] = i;
        }
        List<Step> found = new ArrayList<>();
        int offset = 0;
        for (int at = 0; at + GRAM <= edited.length;) {
            // The alignment of the last match is kept unless another is clearly longer.
            int from = at + offset;
            int best = from >= 0 && from < original.length ? same(original, from, edited, at) : 0;
            int probes = 0;
            for (int i = heads[hash(edited, at)]; i >= 0 && probes < PROBES; i = older[i], probes++) {
                int length = same(original, i, edited, at);
                if (length > best + 4) {
                    best = length;
                    from = i;
                }
            }
            if (best < ANCHOR) {
                at++;
                continue;
            }
            offset = from - at;
            found.add(new Step(from, at, best));
            at += best;
        }
        return found;
    }

    /** Joins matches with one alignment and widens them over nearly equal content, as moved numbers leave behind. */
    private static List<Step> grow(List<Step> anchors, byte[] original, byte[] edited) {
        List<Step> joined = new ArrayList<>();
        for (Step next : anchors) {
            Step last = joined.isEmpty() ? null : joined.get(joined.size() - 1);
            if (last != null && last.source - last.target == next.source - next.target) {
                int start = last.length;
                int gap = next.target - last.target - start;
                int equal = 0;
                for (int k = 0; k < gap; k++) {
                    equal += original[last.source + start + k] == edited[last.target + start + k] ? 1 : 0;
                }
                if (equal * 2 >= gap) {
                    joined.set(joined.size() - 1, new Step(last.source, last.target, start + gap + next.length));
                    continue;
                }
            }
            joined.add(next);
        }
        List<Step> steps = new ArrayList<>();
        int covered = 0;
        for (int i = 0; i < joined.size(); i++) {
            Step step = joined.get(i);
            int back = reach(original, step.source - 1, edited, step.target - 1, -1, step.target - covered);
            int source = step.source - back;
            int target = step.target - back;
            int length = step.length + back;
            int limit = (i + 1 < joined.size() ? joined.get(i + 1).target : edited.length) - target - length;
            length += reach(original, source + length, edited, target + length, 1, limit);
            steps.add(new Step(source, target, length));
            covered = target + length;
        }
        return steps;
    }

    private static int reach(byte[] a, int i, byte[] b, int j, int way, int limit) {
        int best = 0;
        int score = 0;
        int bestScore = 0;
        for (int k = 0; k < limit && i >= 0 && i < a.length && j >= 0 && j < b.length; k++, i += way, j += way) {
            score += a[i] == b[j] ? 1 : -1;
            if (score > bestScore) {
                bestScore = score;
                best = k + 1;
            }
        }
        return best;
    }
}
