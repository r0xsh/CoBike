package app.organicmaps.routing;

import android.app.Dialog;
import android.content.Context;
import android.os.Bundle;
import android.print.PrintManager;
import android.view.KeyEvent;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.FrameLayout;
import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import androidx.recyclerview.widget.LinearLayoutManager;
import androidx.recyclerview.widget.RecyclerView;
import app.organicmaps.R;
import app.organicmaps.sdk.Framework;
import app.organicmaps.sdk.routing.RouteStepInfo;
import app.organicmaps.sdk.util.Utils;
import app.organicmaps.sdk.util.log.Logger;
import app.organicmaps.util.SharingUtils;
import app.organicmaps.util.UiUtils;
import com.google.android.material.bottomsheet.BottomSheetBehavior;
import com.google.android.material.bottomsheet.BottomSheetDialog;
import com.google.android.material.bottomsheet.BottomSheetDialogFragment;

public class DirectionsPreviewBottomSheet
        extends BottomSheetDialogFragment implements View.OnClickListener
{
    private static final String TAG = DirectionsPreviewBottomSheet.class.getSimpleName();

    DirectionsStepViewAdapter mDirectionsStepViewAdapter;

    // Keeps the page alive until it's loaded and passed to the print framework.
    @Nullable
    private WebView mPrintView;

    @Override
    public View onCreateView(LayoutInflater inflater, @Nullable ViewGroup container, @Nullable Bundle savedInstanceState)
    {
        View v = inflater.inflate(R.layout.directions_bottom_sheet, container, false);

        RecyclerView directionsStepList = v.findViewById(R.id.directions_step_list);
        LinearLayoutManager layoutManager = new LinearLayoutManager(getContext());
        directionsStepList.setLayoutManager(layoutManager);

        final RouteStepInfo[] steps = Framework.nativeGetRouteSteps(Utils.getLanguageCode());
        mDirectionsStepViewAdapter = new DirectionsStepViewAdapter(
            getContext(), steps, segmentIndex -> {
              Framework.nativePreviewTurn(segmentIndex);
              dismiss();
            });

        directionsStepList.setAdapter(mDirectionsStepViewAdapter);

        final View shareButton = v.findViewById(R.id.btn__share_cue_sheet);
        final View printButton = v.findViewById(R.id.btn__print_cue_sheet);
        if (steps == null || steps.length == 0)
        {
            UiUtils.hide(shareButton, printButton);
        }
        else
        {
            shareButton.setOnClickListener(view -> {
                final CueSheet cueSheet = CueSheet.create(requireContext(), steps);
                SharingUtils.shareText(requireContext(), cueSheet.title, cueSheet.toText());
            });
            printButton.setOnClickListener(view -> print(CueSheet.create(requireContext(), steps)));
        }

        return v;
    }

    private void print(@NonNull CueSheet cueSheet)
    {
        // Printing is possible from an activity context only.
        final Context context = requireActivity();
        final PrintManager printManager = (PrintManager) context.getSystemService(Context.PRINT_SERVICE);
        if (printManager == null)
        {
            Logger.w(TAG, "Printing is not supported");
            return;
        }

        mPrintView = new WebView(context);
        mPrintView.setWebViewClient(new WebViewClient() {
            @Override
            public void onPageFinished(WebView view, String url)
            {
                // Skip if the sheet was closed or the button was pressed again in the meantime.
                if (view != mPrintView || !isAdded())
                    return;
                mPrintView = null;
                printManager.print(cueSheet.title, view.createPrintDocumentAdapter(cueSheet.title), null);
            }
        });
        mPrintView.loadDataWithBaseURL(null, cueSheet.toHtml(), "text/html", "utf-8", null);
    }

    @NonNull
    @Override
    public Dialog onCreateDialog(@Nullable Bundle savedInstanceState)
    {
        Dialog dialog = super.onCreateDialog(savedInstanceState);
        dialog.setCanceledOnTouchOutside(true);

        dialog.setOnShowListener(dialogInterface -> {
            FrameLayout bottomSheet =
                    ((BottomSheetDialog) dialogInterface).findViewById(com.google.android.material.R.id.design_bottom_sheet);

            if (bottomSheet != null) {
                BottomSheetBehavior<FrameLayout> behavior = BottomSheetBehavior.from(bottomSheet);
                behavior.setState(BottomSheetBehavior.STATE_HALF_EXPANDED);
            }
        });

        dialog.setOnKeyListener((dialog1, keyCode, event) -> {
            if (keyCode == KeyEvent.KEYCODE_BACK && event.getAction() == KeyEvent.ACTION_UP)
            {
                dismiss();
                return true;
            }

            return false;
        });

        return dialog;
    }

    @Override
    public void onClick(View v)
    {
        // no implementation
    }

}
