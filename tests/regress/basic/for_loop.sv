module for_loop;
    integer i;
    initial begin
        for (i = 0; i < 4; i++) begin
            $display("loop %d", i);
        end
    end
endmodule
